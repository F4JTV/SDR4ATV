// SPDX-License-Identifier: GPL-3.0-or-later
#include "RtlSdrSource.h"
#include "../core/ThreadUtil.h"
#include "../radio/SampleConvert.h"
#if defined(__ANDROID__)
#include "../platform/AndroidPlatform.h"
#endif

#include <rtl-sdr.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace sdr4atv {

const RxRadioCaps& RtlSdrSource::caps()
{
    // 2.4 Msps is the highest rate that every computer takes without losses
    static const RxRadioCaps c{ { 0.25e6, 1.024e6, 1.4e6, 1.8e6, 2.048e6, 2.4e6 }, 24e6, 1766e6, 0.8, false };
    return c;
}

std::vector<RtlSdrInfo> RtlSdrSource::list()
{
    std::vector<RtlSdrInfo> out;
#if defined(__ANDROID__)
    // from the USB manager; the serial number is not readable before the permission
    for (const auto& a : android::listUsbRadios(android::UsbRadio::RtlSdr))
        out.push_back({ std::string(), a.product });
#else
    const uint32_t n = rtlsdr_get_device_count();
    for (uint32_t i = 0; i < n; i++) {
        char maker[256] = {}, product[256] = {}, serial[256] = {};
        rtlsdr_get_device_usb_strings(i, maker, product, serial);
        RtlSdrInfo d;
        d.serial = serial;
        d.name = product[0] ? std::string(maker) + " " + product : std::string(rtlsdr_get_device_name(i));
        out.push_back(d);
    }
#endif
    return out;
}

bool RtlSdrSource::open(const RxRadioConfig& c, const std::atomic<bool>& abort, std::string& error)
{
    close();
#if defined(__ANDROID__)
    m_fd = android::openUsbRadio(android::UsbRadio::RtlSdr, abort);
    if (m_fd < 0) {
        error = m_fd == android::NoAnswer || m_fd == android::RadioRefused
                    ? "Allow SDR4ATV to use the RTL-SDR in the Android dialog, then start again"
                    : "No RTL-SDR found: plug it in with a USB OTG adapter";
        return false;
    }
    if (rtlsdr_open_by_fd(&m_dev, m_fd) < 0) {
        m_dev = nullptr;
        android::closeUsbRadio(m_fd);
        error = "Cannot open the RTL-SDR: unplug it, plug it in again and close the other apps that use it";
        return false;
    }
#else
    (void)abort;
    const uint32_t count = rtlsdr_get_device_count();
    if (count == 0) {
        error = "No RTL-SDR found: check the USB connection and the permissions";
        return false;
    }
    int index = 0;
    if (!m_serial.empty()) {
        index = rtlsdr_get_index_by_serial(m_serial.c_str());
        if (index < 0) {
            error = "The selected RTL-SDR is not connected";
            return false;
        }
    }
    if (rtlsdr_open(&m_dev, uint32_t(index)) < 0) {
        m_dev = nullptr;
#if defined(_WIN32)
        error = "Cannot open the RTL-SDR: install its driver in the settings, and close the other programs that use it";
#else
        error = "Cannot open the RTL-SDR: it is in use by another program, or the USB permissions are missing (see the README)";
#endif
        return false;
    }
#endif
    int r = rtlsdr_set_sample_rate(m_dev, uint32_t(std::lround(c.sampleRate)));
    if (r < 0) {
        error = "The RTL-SDR does not take this sample rate";
        close();
        return false;
    }
    m_rate = double(rtlsdr_get_sample_rate(m_dev));
    rtlsdr_set_tuner_bandwidth(m_dev, 0); // automatic
    const int gains = rtlsdr_get_tuner_gains(m_dev, nullptr);
    m_gains.assign(size_t(std::max(0, gains)), 0);
    if (gains > 0)
        rtlsdr_get_tuner_gains(m_dev, m_gains.data());
    if (!setFrequency(c.frequencyHz)) {
        error = "The tuner of this RTL-SDR does not reach this frequency";
        close();
        return false;
    }
    m_agc = c.agc;
    setGain(c.gainDb, 0.0);
    setAgc(c.agc);
    m_bias = c.biasTee;
    rtlsdr_set_bias_tee(m_dev, m_bias ? 1 : 0);
    return true;
}

void RtlSdrSource::close()
{
    stopRx();
    if (m_dev) {
        if (m_bias)
            rtlsdr_set_bias_tee(m_dev, 0);
        rtlsdr_close(m_dev);
        m_dev = nullptr;
#if defined(__ANDROID__)
        android::closeUsbRadio(m_fd);
#endif
    }
}

bool RtlSdrSource::setFrequency(double hz)
{
    if (!m_dev || hz < 1.0 || hz > 4e9)
        return false;
    return rtlsdr_set_center_freq(m_dev, uint32_t(std::llround(hz))) == 0 && rtlsdr_get_pll_locked(m_dev) != 0; // negative: not reported
}

void RtlSdrSource::setGain(double db, double)
{
    m_gain = db;
    if (!m_dev || m_agc || m_gains.empty())
        return;
    const int want = int(std::lround(db * 10.0));
    const int best = *std::min_element(m_gains.begin(), m_gains.end(),
                                       [&](int a, int b) { return std::abs(a - want) < std::abs(b - want); });
    rtlsdr_set_tuner_gain_mode(m_dev, 1);
    rtlsdr_set_tuner_gain(m_dev, best);
}

void RtlSdrSource::setAgc(bool on)
{
    m_agc = on;
    if (!m_dev)
        return;
    rtlsdr_set_agc_mode(m_dev, 0); // digital: only makes the samples bigger
    if (on)
        rtlsdr_set_tuner_gain_mode(m_dev, 0);
    else
        setGain(m_gain, 0.0);
}

void RtlSdrSource::callback(unsigned char* buf, uint32_t len, void* ctx)
{
    auto* self = static_cast<RtlSdrSource*>(ctx);
    const size_t n = len / 2;
    self->m_buffer.resize(n);
    convertU8(buf, self->m_buffer.data(), n);
    self->m_handler(self->m_buffer.data(), n);
}

bool RtlSdrSource::startRx(Samples handler, std::string& error)
{
    if (!m_dev || rtlsdr_reset_buffer(m_dev) < 0) {
        error = "The RTL-SDR does not answer";
        return false;
    }
    m_handler = std::move(handler);
    m_streaming = true;
    m_thread = std::thread([this] {
        setThreadName("rx-rtlsdr");
        raiseThreadPriority();
        // about 20 ms per block, in multiples of 16 KB; 60 ms on Windows,
        // which leaves the program aside for longer at times (15 blocks wait)
#if defined(_WIN32)
        constexpr double seconds = 0.06;
#else
        constexpr double seconds = 0.02;
#endif
        const uint32_t block = uint32_t(std::clamp(int(m_rate * 2.0 * seconds / 16384.0) * 16384, 16384, 262144));
        rtlsdr_read_async(m_dev, &RtlSdrSource::callback, this, 15, block);
        m_streaming = false; // stopped, or unplugged
    });
    return true;
}

void RtlSdrSource::stopRx()
{
    if (!m_thread.joinable())
        return;
    // cancel_async only works once the transfers are running: ask until the
    // thread ends
    while (m_streaming) {
        rtlsdr_cancel_async(m_dev);
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    m_thread.join();
}

} // namespace sdr4atv
