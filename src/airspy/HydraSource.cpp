// SPDX-License-Identifier: GPL-3.0-or-later
#include "HydraSource.h"
#if defined(__ANDROID__)
#include "../platform/AndroidPlatform.h"
#endif

#include <hydrasdr.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace sdr4atv {

const RxRadioCaps& HydraSource::caps()
{
    // (libhydrasdr can also divide 2.5 Msps by 2 to 64: too narrow to look
    // around)
    static const RxRadioCaps c{ { 2.5e6, 5e6, 10e6 }, 24e6, 1800e6, 0.8, false };
    return c;
}

std::vector<AirspyInfo> HydraSource::list()
{
    std::vector<AirspyInfo> out;
#if defined(__ANDROID__)
    // from the USB manager; the serial number is not readable before the permission
    for (const auto& a : android::listUsbRadios(android::UsbRadio::HydraSdr))
        out.push_back({ std::string(), a.product });
#else
    uint64_t serials[8] = {};
    const int n = hydrasdr_list_devices(serials, 8);
    for (int i = 0; i < n; i++) {
        char text[24];
        std::snprintf(text, sizeof(text), "%016llX", static_cast<unsigned long long>(serials[i]));
        out.push_back({ text, "HydraSDR RFOne" });
    }
#endif
    return out;
}

bool HydraSource::open(const RxRadioConfig& c, const std::atomic<bool>& abort, std::string& error)
{
    close();
#if defined(__ANDROID__)
    m_fd = android::openUsbRadio(android::UsbRadio::HydraSdr, abort);
    if (m_fd < 0) {
        error = m_fd == android::NoAnswer || m_fd == android::RadioRefused
                    ? "Allow SDR4ATV to use the HydraSDR in the Android dialog, then start again"
                    : "No HydraSDR found: plug it in with a USB OTG adapter";
        return false;
    }
    if (hydrasdr_open_fd(&m_dev, m_fd) != HYDRASDR_SUCCESS) {
        m_dev = nullptr;
        android::closeUsbRadio(m_fd);
        error = "Cannot open the HydraSDR: unplug it, plug it in again and close the other apps that use it";
        return false;
    }
#else
    (void)abort;
    const auto found = list();
    if (found.empty()) {
#if defined(_WIN32) // which only shows the ones that can be opened
        error = "No HydraSDR found: check the USB connection and the WinUSB driver, and close the other programs that use it";
#else
        error = "No HydraSDR found: check the USB connection and the permissions";
#endif
        return false;
    }
    const std::string& serial = m_serial.empty() ? found.front().serial : m_serial;
    if (std::none_of(found.begin(), found.end(), [&](const AirspyInfo& a) { return a.serial == serial; })) {
        error = "The selected HydraSDR is not connected";
        return false;
    }
    if (hydrasdr_open_sn(&m_dev, std::strtoull(serial.c_str(), nullptr, 16)) != HYDRASDR_SUCCESS) {
        m_dev = nullptr;
#if defined(_WIN32)
        error = "Cannot open the HydraSDR: install its driver in the settings, and close the other programs that use it";
#else
        error = "Cannot open the HydraSDR: it is in use by another program, or the USB permissions are missing (see the README)";
#endif
        return false;
    }
#endif
    uint32_t count = 0;
    hydrasdr_get_samplerates(m_dev, &count, 0);
    std::vector<uint32_t> rates(std::min<uint32_t>(count, 32));
    if (!rates.empty())
        hydrasdr_get_samplerates(m_dev, rates.data(), uint32_t(rates.size()));
    const uint32_t rate = enoughRate(rates, c.sampleRate);
    // 12 bits per sample on USB instead of 16: 30 MB/s instead of 40 at 10 Msps,
    // which is the limit of USB 2. (An old firmware refuses: 16 bits then.)
    hydrasdr_set_packing(m_dev, rate > 5000000 ? 1 : 0);
    if (rate == 0 || hydrasdr_set_sample_type(m_dev, HYDRASDR_SAMPLE_FLOAT32_IQ) != HYDRASDR_SUCCESS ||
        hydrasdr_set_samplerate(m_dev, rate) != HYDRASDR_SUCCESS) {
        error = "The HydraSDR does not take this sample rate";
        close();
        return false;
    }
    m_rate = rate;
    hydrasdr_set_rf_port(m_dev, hydrasdr_rf_port_t(std::clamp(m_input, 0, 2)));
    if (!setFrequency(c.frequencyHz)) {
        error = "The HydraSDR cannot be tuned to this frequency";
        close();
        return false;
    }
    setGain(c.gainDb, c.gain2Db);
    m_bias = c.biasTee && m_input == 0; // only ANT has it
    hydrasdr_set_rf_bias(m_dev, m_bias ? 1 : 0);
    return true;
}

void HydraSource::close()
{
    stopRx();
    if (m_dev) {
        if (m_bias)
            hydrasdr_set_rf_bias(m_dev, 0);
        hydrasdr_close(m_dev);
        m_dev = nullptr;
#if defined(__ANDROID__)
        android::closeUsbRadio(m_fd);
#endif
    }
}

struct HydraCallback {
    static int rx(hydrasdr_transfer* t)
    {
        auto* self = static_cast<HydraSource*>(t->ctx);
        self->m_lost = t->dropped_samples; // since the start
        self->m_handler(static_cast<const std::complex<float>*>(t->samples), size_t(t->sample_count));
        return 0;
    }
};

bool HydraSource::startRx(Samples handler, std::string& error)
{
    m_handler = std::move(handler);
    m_lost = 0;
    if (!m_dev || hydrasdr_start_rx(m_dev, &HydraCallback::rx, this) != HYDRASDR_SUCCESS) {
        error = "The HydraSDR does not start";
        return false;
    }
    m_rx = true;
    return true;
}

void HydraSource::stopRx()
{
    if (m_dev && m_rx)
        hydrasdr_stop_rx(m_dev);
    m_rx = false;
}

bool HydraSource::setFrequency(double hz)
{
    return m_dev && hz >= caps().minHz && hz <= caps().maxHz &&
           hydrasdr_set_freq(m_dev, uint64_t(std::llround(hz))) == HYDRASDR_SUCCESS;
}

void HydraSource::setGain(double step, double sensitivity)
{
    if (!m_dev)
        return;
    const auto value = uint8_t(std::clamp(std::lround(step), 0L, 21L));
    hydrasdr_set_gain(m_dev, sensitivity > 0.5 ? HYDRASDR_GAIN_TYPE_SENSITIVITY : HYDRASDR_GAIN_TYPE_LINEARITY, value);
}

bool HydraSource::streaming() const
{
    return m_dev && m_rx && hydrasdr_is_streaming(m_dev) == HYDRASDR_TRUE;
}

} // namespace sdr4atv
