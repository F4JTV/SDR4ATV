// SPDX-License-Identifier: GPL-3.0-or-later
#include "PlutoDevice.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <mutex>

namespace sdr4atv {

namespace {

constexpr const char* kPhyName = "ad9361-phy";
constexpr const char* kDacName = "cf-ad9361-dds-core-lpc";

// Below this rate the converter only works with its programmable filter
constexpr long kMaxRateNeedingFilter = 25000000 / 12;

// Programmable filter of both directions (x4 interpolation, /4 decimation,
// 128 taps, symmetric: first half). Flat within 0.01 dB up to 0.426 of the sample rate, the edge of the
// widest OFDM signal (DVB-T2 extended carrier mode, no oversampling), and
// 68 dB down on the images.
constexpr int kTaps = 128;
constexpr int kHalfFilter[kTaps / 2] = {
    -2,   -1,    2,     6,    9,    9,    4,    -6,   -16,   -19,   -10,   9,     28,   35,   21,    -11,
    -46,  -60,   -40,   12,   70,   97,   69,   -11,  -102,  -149,  -111,  5,     142,  219,  172,   8,
    -194, -312,  -258,  -31,  258,  437,  376,  68,   -338,  -605,  -542,  -128,  441,  838,  781,   223,
    -582, -1179, -1151, -385, 797,  1746, 1804, 700,  -1201, -2939, -3338, -1554, 2448, 7747, 12742, 15766
};

std::string filterConfig()
{
    // The driver wants the receive filter in the same table
    std::string s = "RX 3 GAIN -6 DEC 4\nTX 3 GAIN 0 INT 4\n";
    for (int i = 0; i < kTaps; i++) {
        const std::string t = std::to_string(kHalfFilter[i < kTaps / 2 ? i : kTaps - 1 - i]);
        s += t + "," + t + "\n";
    }
    return s + "\n";
}

std::string number(double v, int decimals)
{
    // not printf: the decimal separator would follow the locale
    const long long unit = decimals == 6 ? 1000000 : 1;
    const long long n = std::llround(std::fabs(v) * double(unit));
    std::string s = (v < 0 && n != 0 ? "-" : "") + std::to_string(n / unit);
    if (decimals == 6) {
        std::string f = std::to_string(n % unit);
        s += "." + std::string(6 - f.size(), '0') + f;
    }
    return s;
}

std::string megahertz(double hz)
{
    char text[32];
    std::snprintf(text, sizeof(text), "%.6g MHz", hz / 1e6);
    return text;
}

std::mutex g_mutex;
std::vector<std::weak_ptr<PlutoDevice>> g_open;

const IioChannel* oscillator(const IioDevice& phy, bool tx)
{
    for (const auto& c : phy.channels)
        if (c.output && c.name == (tx ? "TX_LO" : "RX_LO"))
            return &c;
    return phy.channel(tx ? "altvoltage1" : "altvoltage0", true);
}

} // namespace

std::string PlutoDevice::number(double v, int decimals) { return sdr4atv::number(v, decimals); }
std::string PlutoDevice::megahertz(double hz) { return sdr4atv::megahertz(hz); }

std::vector<PlutoUsbInfo> PlutoDevice::listUsb()
{
    std::vector<PlutoUsbInfo> out;
    for (const auto& d : IioUsbDevice::list())
        out.push_back({ d.serial, d.product, d.accessible });
    return out;
}

bool PlutoDevice::matches(const PlutoTarget& t) const
{
    if (t.network != m_target.network)
        return false;
    if (t.network)
        return t.address == m_target.address;
    return t.usbSerial.empty() || m_target.usbSerial.empty() || t.usbSerial == m_target.usbSerial ||
           t.usbSerial == m_context.attribute("hw_serial");
}

std::shared_ptr<PlutoDevice> PlutoDevice::acquire(const PlutoTarget& target, const std::atomic<bool>& abort,
                                                  std::string& error)
{
    std::lock_guard<std::mutex> lk(g_mutex);
    g_open.erase(std::remove_if(g_open.begin(), g_open.end(), [](const auto& w) { return w.expired(); }),
                 g_open.end());
    for (const auto& w : g_open)
        if (auto d = w.lock(); d && d->matches(target))
            return d;
    std::shared_ptr<PlutoDevice> d(new PlutoDevice);
    d->m_target = target;
    std::unique_ptr<IioLink> link;
    if (target.network) {
        link = connectIioTcp(target.address, abort, error);
    } else {
        d->m_usb = IioUsbDevice::open(target.usbSerial, abort, error);
        if (d->m_usb)
            link = IioUsbDevice::openPipe(d->m_usb, error);
    }
    if (!link)
        return nullptr;
    d->m_control = std::make_unique<IioClient>(std::move(link));
    if (!d->m_control->readContext(d->m_context, error))
        return nullptr;
    if (!d->phy() || !d->m_context.device(kPlutoDac) || !d->m_context.device(kPlutoAdc)) {
        error = "This device is not a Pluto (no AD936x transceiver)";
        return nullptr;
    }
    g_open.push_back(d);
    return d;
}

std::unique_ptr<IioClient> PlutoDevice::openStream(const std::atomic<bool>& abort, std::string& error)
{
    auto link = m_target.network ? connectIioTcp(m_target.address, abort, error)
                                 : IioUsbDevice::openPipe(m_usb, error);
    return link ? std::make_unique<IioClient>(std::move(link)) : nullptr;
}

const IioDevice* PlutoDevice::phy() const { return m_context.device(kPhyName); }

const IioChannel* PlutoDevice::lo(bool tx) const { return oscillator(*phy(), tx); }

// "[325000000 1 3800000000]"
void PlutoDevice::frequencyRange(bool tx, double& minHz, double& maxHz)
{
    minHz = 325e6; // as delivered
    maxHz = 3800e6;
    const IioChannel* c = lo(tx);
    std::string text, ignored;
    if (!c || !m_control->read(*phy(), c, "frequency_available", text, ignored))
        return;
    long long low = 0, step = 0, high = 0;
    if (std::sscanf(text.c_str(), "[%lld %lld %lld]", &low, &step, &high) == 3 && low > 0 && high > low) {
        minHz = double(low);
        maxHz = double(high);
    }
}

bool PlutoDevice::probe(const PlutoTarget& target, PlutoInfo& info, const std::atomic<bool>& abort,
                        std::string& error)
{
    const auto d = acquire(target, abort, error);
    if (!d)
        return false;
    info.model = d->m_context.attribute("hw_model");
    info.serial = d->m_context.attribute("hw_serial");
    info.firmware = d->m_context.attribute("fw_version");
    d->frequencyRange(true, info.minHz, info.maxHz);
    return true;
}

bool PlutoDevice::filterEnabled() const
{
    const IioDevice* phy = this->phy();
    std::string value, ignored;
    const IioChannel* all = phy->channel("out", false);
    const IioChannel* tx = phy->channel("voltage0", true);
    if (phy->has("in_out_voltage_filter_fir_en"))
        m_control->read(*phy, nullptr, "in_out_voltage_filter_fir_en", value, ignored);
    else if (all && all->has("voltage_filter_fir_en"))
        m_control->read(*phy, all, "voltage_filter_fir_en", value, ignored);
    else if (tx)
        m_control->read(*phy, tx, "filter_fir_en", value, ignored);
    return std::atoi(value.c_str()) != 0;
}

bool PlutoDevice::enableFilter(bool on, std::string& error)
{
    const IioDevice* phy = this->phy();
    const char* value = on ? "1" : "0";
    // Both directions share the clocks: they are switched together
    if (phy->has("in_out_voltage_filter_fir_en"))
        return m_control->write(*phy, nullptr, "in_out_voltage_filter_fir_en", value, error);
    const IioChannel* all = phy->channel("out", false);
    if (all && all->has("voltage_filter_fir_en"))
        return m_control->write(*phy, all, "voltage_filter_fir_en", value, error);
    return m_control->write(*phy, phy->channel("voltage0", true), "filter_fir_en", value, error);
}

// The order matters: without its filter the converter refuses the low rates.
// (After ad9361_set_bb_rate() of Analog Devices' libad9361.)
bool PlutoDevice::setSampleRate(long rate, std::string& error)
{
    if (rate == std::lround(m_rate.load()))
        return true;
    const IioDevice* phy = this->phy();
    const IioChannel* tx = phy->channel("voltage0", true);
    const auto writeRate = [&](long r) {
        return m_control->write(*phy, tx, "sampling_frequency", std::to_string(r), error);
    };
    if (filterEnabled()) {
        std::string current;
        if (!m_control->read(*phy, tx, "sampling_frequency", current, error))
            return false;
        if (std::atol(current.c_str()) <= kMaxRateNeedingFilter && !writeRate(3000000))
            return false;
        if (!enableFilter(false, error))
            return false;
    }
    if (!m_control->writeRaw(*phy, nullptr, "filter_fir_config", filterConfig(), error))
        return false;
    // Low rate: by way of 3 MHz, where the filter can always be switched on
    // (4 x the rate left by another program may exceed what the chip takes)
    const bool ok = rate <= kMaxRateNeedingFilter
                        ? writeRate(3000000) && enableFilter(true, error) && writeRate(rate)
                        : writeRate(rate) && enableFilter(true, error);
    if (!ok) {
        error = "The Pluto does not take " + number(double(rate), 0) + " samples per second (" + error + ")";
        return false;
    }
    std::string text;
    if (!m_control->read(*phy, tx, "sampling_frequency", text, error))
        return false;
    if (std::labs(std::atol(text.c_str()) - rate) > 2) {
        error = "The Pluto runs at " + text + " samples per second instead of " + number(double(rate), 0);
        return false;
    }
    m_rate = double(rate);
    return true;
}

} // namespace sdr4atv
