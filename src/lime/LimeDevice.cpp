// SPDX-License-Identifier: GPL-3.0-or-later
#include "LimeDevice.h"
#if defined(__ANDROID__)
#include "../platform/AndroidPlatform.h"
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace sdr4atv {

namespace {

std::mutex g_mutex;
std::vector<std::weak_ptr<LimeDevice>> g_open;

// "LimeSDR Mini, media=USB 3.0, module=FT601, addr=24607:1027, serial=1D4C3B3D"
std::string field(const std::string& info, const std::string& key)
{
    const size_t at = info.find(key + "=");
    if (at == std::string::npos)
        return {};
    const size_t from = at + key.size() + 1;
    return info.substr(from, info.find(',', from) - from);
}

std::string megahertz(double hz)
{
    char text[32];
    std::snprintf(text, sizeof(text), "%.6g MHz", hz / 1e6);
    return text;
}

struct Entry {
    std::string info, serial, name;
};

std::vector<Entry> enumerate(const LimeApi& api)
{
    std::vector<Entry> out;
    const int n = api.GetDeviceList(nullptr);
    if (n <= 0)
        return out;
    std::vector<char> text(size_t(n + 4) * sizeof(LmsInfo), '\0');
    const int got = api.GetDeviceList(reinterpret_cast<LmsInfo*>(text.data()));
    for (int i = 0; i < std::min(n, got); i++) {
        Entry e;
        e.info = text.data() + size_t(i) * sizeof(LmsInfo);
        e.serial = field(e.info, "serial");
        e.name = e.info.substr(0, e.info.find(','));
        out.push_back(e);
    }
    return out;
}

} // namespace

std::vector<LimeInfo> LimeDevice::list()
{
    std::vector<LimeInfo> out;
#if defined(__ANDROID__)
    // from the USB manager; the serial number is not readable before the permission
    for (const auto& a : android::listUsbRadios(android::UsbRadio::Lime))
        out.push_back({ std::string(), a.product });
#else
    std::lock_guard<std::mutex> lk(g_mutex);
    if (const LimeApi* api = LimeApi::get())
        for (const auto& e : enumerate(*api))
            out.push_back({ e.serial, e.name });
#endif
    return out;
}

std::shared_ptr<LimeDevice> LimeDevice::acquire(const std::string& serial, const std::atomic<bool>& abort,
                                                std::string& error)
{
    std::lock_guard<std::mutex> lk(g_mutex);
    const LimeApi* api = LimeApi::get(&error);
    if (!api)
        return nullptr;
    g_open.erase(std::remove_if(g_open.begin(), g_open.end(), [](const auto& w) { return w.expired(); }),
                 g_open.end());
    for (const auto& w : g_open)
        if (auto d = w.lock(); d && (serial.empty() || d->m_serial == serial))
            return d;
    std::shared_ptr<LimeDevice> d(new LimeDevice);
    d->m_api = api;
#if defined(__ANDROID__)
    d->m_fd = android::openUsbRadio(android::UsbRadio::Lime, abort);
    if (d->m_fd < 0) {
        error = d->m_fd == android::NoAnswer || d->m_fd == android::RadioRefused
                    ? "Allow SDR4ATV to use the LimeSDR in the Android dialog, then start again"
                    : "No LimeSDR found: plug it in with a USB OTG adapter";
        return nullptr;
    }
    api->setUsb(d->m_fd);
#else
    (void)abort;
#endif
    const auto devices = enumerate(*api);
    const auto it = std::find_if(devices.begin(), devices.end(),
                                 [&](const Entry& e) { return serial.empty() || e.serial == serial; });
    if (it == devices.end()) {
        error = devices.empty() ? "No LimeSDR found: check the USB connection and the permissions"
                                : "The selected LimeSDR is not connected";
        return nullptr;
    }
    d->m_serial = it->serial;
    d->m_name = it->name;
    LmsInfo info = {};
    std::strncpy(info, it->info.c_str(), sizeof(info) - 1);
    if (api->Open(&d->m_dev, info, nullptr) != 0) {
        d->m_dev = nullptr;
        error = d->errorText("Cannot open the LimeSDR");
        return nullptr;
    }
    if (api->Init(d->m_dev) != 0) {
        error = d->errorText("The LimeSDR does not start");
        return nullptr;
    }
    g_open.push_back(d);
    return d;
}

LimeDevice::~LimeDevice()
{
    if (m_dev)
        m_api->Close(m_dev);
#if defined(__ANDROID__)
    if (m_fd >= 0) {
        m_api->setUsb(-1);
        android::closeUsbRadio(m_fd);
    }
#endif
}

std::string LimeDevice::errorText(const char* what) const
{
    const char* detail = m_api->GetLastErrorMessage();
    return detail && *detail ? std::string(what) + ": " + detail : std::string(what);
}

void LimeDevice::frequencyRange(bool tx, double& minHz, double& maxHz) const
{
    LmsRange r{ 30e6, 3.8e9, 1.0 };
    if (m_api->GetLOFrequencyRange(m_dev, tx, &r) != 0 || r.max <= r.min)
        r = { 30e6, 3.8e9, 1.0 };
    minHz = r.min;
    maxHz = r.max;
}

void LimeDevice::setReceiveStream(LmsStream* s)
{
    std::lock_guard<std::mutex> lk(receiving);
    m_rxStream = s;
}

bool LimeDevice::setSampleRate(double rate, std::string& error)
{
    if (std::fabs(rate - m_rate) < 1.0)
        return true;
    pauseWanted = true;
    std::lock_guard<std::mutex> lk(receiving);
    pauseWanted = false;
    if (m_rxStream)
        m_api->StopStream(m_rxStream);
    const bool ok = m_api->SetSampleRate(m_dev, rate, 0) == 0;
    if (ok) {
        double host = rate, rf = 0.0;
        m_api->GetSampleRate(m_dev, false, 0, &host, &rf);
        m_rate = host > 0.0 ? host : rate;
    } else {
        error = errorText("The LimeSDR does not take this sample rate");
    }
    if (m_rxStream)
        m_api->StartStream(m_rxStream);
    return ok;
}

bool LimeDevice::enable(bool tx, const Path& p, std::string& error)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    double minHz = 0.0, maxHz = 0.0;
    frequencyRange(tx, minHz, maxHz);
    if (p.frequencyHz < minHz || p.frequencyHz > maxHz) {
        error = std::string("This LimeSDR ") + (tx ? "transmits" : "receives") + " from " + megahertz(minHz) + " to " +
                megahertz(maxHz) + ", not on " + megahertz(p.frequencyHz);
        return false;
    }
    if (m_api->EnableChannel(m_dev, tx, 0, true) != 0) {
        error = errorText("The LimeSDR does not start");
        return false;
    }
    m_api->SetGaindB(m_dev, tx, 0, 0); // silent while it is being set up
    if (p.sampleRate > 0.0 && !setSampleRate(p.sampleRate, error))
        return false;
    if (m_api->SetLOFrequency(m_dev, tx, 0, p.frequencyHz) != 0) {
        error = errorText("The LimeSDR cannot be tuned");
        return false;
    }
    // Connector: the library knows the boards that switch it by themselves
    // (Mini); elsewhere, the usual one for the band
    if (m_api->SetAntenna(m_dev, tx, 0, size_t(p.antenna)) != 0 && p.antenna == 255) {
        const bool high = p.frequencyHz > 1.9e9;
        m_api->SetAntenna(m_dev, tx, 0, tx ? (high ? 2 : 1) : (high ? 1 : 2));
    }
    LmsRange bw{ tx ? 5e6 : 1.4001e6, 130e6, 1.0 };
    m_api->GetLPFBWRange(m_dev, tx, &bw);
    m_api->SetLPFBW(m_dev, tx, 0, std::clamp(p.filterHz, bw.min, bw.max));
    m_api->SetGaindB(m_dev, tx, 0, p.gainDb);
    return true;
}

void LimeDevice::disable(bool tx)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    m_api->SetGaindB(m_dev, tx, 0, 0);
    m_api->EnableChannel(m_dev, tx, 0, false);
}

bool LimeDevice::setFrequency(bool tx, double hz)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    return m_api->SetLOFrequency(m_dev, tx, 0, hz) == 0;
}

void LimeDevice::setGain(bool tx, unsigned db)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    m_api->SetGaindB(m_dev, tx, 0, std::min(73u, db));
}

bool LimeDevice::calibrate(bool tx, double bandwidthHz)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    return m_api->Calibrate(m_dev, tx, 0, std::clamp(bandwidthHz, 2.5e6, 120e6), 0) == 0;
}

} // namespace sdr4atv
