// SPDX-License-Identifier: GPL-3.0-or-later
#include "AirspySource.h"
#if defined(__ANDROID__)
#include "../platform/AndroidPlatform.h"
#endif

#include <airspy.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace sdr4atv {

uint32_t enoughRate(std::vector<uint32_t> rates, double wanted)
{
    std::sort(rates.begin(), rates.end());
    for (uint32_t r : rates)
        if (r >= wanted * 0.8)
            return r;
    return rates.empty() ? 0 : rates.back();
}

const RxRadioCaps& AirspySource::caps()
{
    // 2.5 and 10 Msps are those of the R2, 3 and 6 Msps those of the Mini:
    // each takes the nearest of its own that is enough, see enoughRate(). The
    // samples of the radio are real ones at twice the rate; libairspy makes
    // complex ones of them, so there is no peak at the centre.
    static const RxRadioCaps c{ { 2.5e6, 3e6, 6e6, 10e6 }, 24e6, 1750e6, 0.8, false };
    return c;
}

std::vector<AirspyInfo> AirspySource::list()
{
    std::vector<AirspyInfo> out;
#if defined(__ANDROID__)
    // from the USB manager; the serial number is not readable before the permission
    for (const auto& a : android::listUsbRadios(android::UsbRadio::Airspy))
        out.push_back({ std::string(), a.product });
#else
    uint64_t serials[8] = {};
    const int n = airspy_list_devices(serials, 8);
    for (int i = 0; i < n; i++) {
        char text[24];
        std::snprintf(text, sizeof(text), "%016llX", static_cast<unsigned long long>(serials[i]));
        out.push_back({ text, "Airspy" });
    }
#endif
    return out;
}

bool AirspySource::open(const RxRadioConfig& c, const std::atomic<bool>& abort, std::string& error)
{
    close();
#if defined(__ANDROID__)
    m_fd = android::openUsbRadio(android::UsbRadio::Airspy, abort);
    if (m_fd < 0) {
        error = m_fd == android::NoAnswer || m_fd == android::RadioRefused
                    ? "Allow SDR4ATV to use the Airspy in the Android dialog, then start again"
                    : "No Airspy found: plug it in with a USB OTG adapter";
        return false;
    }
    if (airspy_open_fd(&m_dev, m_fd) != AIRSPY_SUCCESS) {
        m_dev = nullptr;
        android::closeUsbRadio(m_fd);
        error = "Cannot open the Airspy: unplug it, plug it in again and close the other apps that use it";
        return false;
    }
#else
    (void)abort;
    // by its serial number in all cases: an older HydraSDR has the same USB
    // numbers as an Airspy
    const auto found = list();
    if (found.empty()) {
#if defined(_WIN32) // which only shows the ones that can be opened
        error = "No Airspy found: check the USB connection and the WinUSB driver, and close the other programs that use it";
#else
        error = "No Airspy found: check the USB connection and the permissions";
#endif
        return false;
    }
    const std::string& serial = m_serial.empty() ? found.front().serial : m_serial;
    if (std::none_of(found.begin(), found.end(), [&](const AirspyInfo& a) { return a.serial == serial; })) {
        error = "The selected Airspy is not connected";
        return false;
    }
    if (airspy_open_sn(&m_dev, std::strtoull(serial.c_str(), nullptr, 16)) != AIRSPY_SUCCESS) {
        m_dev = nullptr;
#if defined(_WIN32)
        error = "Cannot open the Airspy: install its driver in the settings, and close the other programs that use it";
#else
        error = "Cannot open the Airspy: it is in use by another program, or the USB permissions are missing (see the README)";
#endif
        return false;
    }
#endif
    uint32_t count = 0;
    airspy_get_samplerates(m_dev, &count, 0);
    std::vector<uint32_t> rates(std::min<uint32_t>(count, 32));
    if (!rates.empty())
        airspy_get_samplerates(m_dev, rates.data(), uint32_t(rates.size()));
    const uint32_t rate = enoughRate(rates, c.sampleRate);
    // 12 bits per sample on USB instead of 16: 30 MB/s instead of 40 at 10 Msps,
    // which is the limit of USB 2. (An old firmware refuses: 16 bits then.)
    airspy_set_packing(m_dev, rate > 5000000 ? 1 : 0);
    if (rate == 0 || airspy_set_sample_type(m_dev, AIRSPY_SAMPLE_FLOAT32_IQ) != AIRSPY_SUCCESS ||
        airspy_set_samplerate(m_dev, rate) != AIRSPY_SUCCESS) {
        error = "The Airspy does not take this sample rate";
        close();
        return false;
    }
    m_rate = rate;
    if (!setFrequency(c.frequencyHz)) {
        error = "The Airspy cannot be tuned to this frequency";
        close();
        return false;
    }
    setGain(c.gainDb, c.gain2Db);
    m_bias = c.biasTee;
    airspy_set_rf_bias(m_dev, m_bias ? 1 : 0);
    return true;
}

void AirspySource::close()
{
    stopRx();
    if (m_dev) {
        if (m_bias)
            airspy_set_rf_bias(m_dev, 0);
        airspy_close(m_dev);
        m_dev = nullptr;
#if defined(__ANDROID__)
        android::closeUsbRadio(m_fd);
#endif
    }
}

struct AirspyCallback {
    static int rx(airspy_transfer* t)
    {
        auto* self = static_cast<AirspySource*>(t->ctx);
        self->m_lost += t->dropped_samples;
        self->m_handler(static_cast<const std::complex<float>*>(t->samples), size_t(t->sample_count));
        return 0;
    }
};

bool AirspySource::startRx(Samples handler, std::string& error)
{
    m_handler = std::move(handler);
    m_lost = 0;
    if (!m_dev || airspy_start_rx(m_dev, &AirspyCallback::rx, this) != AIRSPY_SUCCESS) {
        error = "The Airspy does not start";
        return false;
    }
    m_rx = true;
    return true;
}

void AirspySource::stopRx()
{
    if (m_dev && m_rx)
        airspy_stop_rx(m_dev);
    m_rx = false;
}

bool AirspySource::setFrequency(double hz)
{
    return m_dev && hz >= caps().minHz && hz <= caps().maxHz &&
           airspy_set_freq(m_dev, uint32_t(std::llround(hz))) == AIRSPY_SUCCESS;
}

void AirspySource::setGain(double step, double sensitivity)
{
    if (!m_dev)
        return;
    const auto value = uint8_t(std::clamp(std::lround(step), 0L, 21L));
    if (sensitivity > 0.5)
        airspy_set_sensitivity_gain(m_dev, value);
    else
        airspy_set_linearity_gain(m_dev, value);
}

bool AirspySource::streaming() const
{
    return m_dev && m_rx && airspy_is_streaming(m_dev) == AIRSPY_TRUE;
}

} // namespace sdr4atv
