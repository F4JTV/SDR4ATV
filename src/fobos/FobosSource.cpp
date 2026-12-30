// SPDX-License-Identifier: GPL-3.0-or-later
#include "FobosSource.h"
#include "../core/ThreadUtil.h"
#if defined(__ANDROID__)
#include "../platform/AndroidPlatform.h"
#endif

#include <fobos.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <sstream>

namespace sdr4atv {

const RxRadioCaps& FobosSource::caps()
{
    // It also does 32, 40, 50 and 80 Msps: more than amateur television needs
    static const RxRadioCaps c{ { 8e6, 10e6, 12.5e6, 16e6, 20e6, 25e6 }, 50e6, 6000e6, 0.8, true };
    return c;
}

std::vector<FobosInfo> FobosSource::list()
{
    std::vector<FobosInfo> out;
#if defined(__ANDROID__)
    // from the USB manager; the serial number is not readable before the permission
    for (const auto& a : android::listUsbRadios(android::UsbRadio::Fobos))
        out.push_back({ std::string(), a.product });
#else
    // the serial numbers, with a space after each: 256 characters at most each
    std::vector<char> text(size_t(std::max(0, fobos_rx_get_device_count()) + 4) * 260, '\0');
    if (fobos_rx_list_devices(text.data()) > 0) {
        std::istringstream serials(text.data());
        for (std::string s; serials >> s;) // no number: it cannot be opened
            out.push_back({ s == "XXXXXXXXXXXX" ? std::string() : s, "Fobos SDR" });
    }
#endif
    return out;
}

bool FobosSource::open(const RxRadioConfig& c, const std::atomic<bool>& abort, std::string& error)
{
    close();
#if defined(__ANDROID__)
    m_fd = android::openUsbRadio(android::UsbRadio::Fobos, abort);
    if (m_fd < 0) {
        error = m_fd == android::NoAnswer || m_fd == android::RadioRefused
                    ? "Allow SDR4ATV to use the Fobos SDR in the Android dialog, then start again"
                    : "No Fobos SDR found: plug it in with a USB OTG adapter";
        return false;
    }
    if (fobos_rx_open_fd(&m_dev, m_fd) != FOBOS_ERR_OK) {
        m_dev = nullptr;
        android::closeUsbRadio(m_fd);
        error = "Cannot open the Fobos SDR: unplug it, plug it in again and close the other apps that use it";
        return false;
    }
#else
    (void)abort;
    const auto found = list();
    if (found.empty()) {
        error = fobos_rx_get_other_count() > 0
                    ? "This Fobos SDR has the \"agile\" firmware: SDR4ATV needs the standard one of RigExpert"
                    : "No Fobos SDR found: check the USB connection";
        return false;
    }
    const auto it = m_serial.empty() ? found.begin() : std::find_if(found.begin(), found.end(), [this](const FobosInfo& f) {
        return f.serial == m_serial;
    });
    if (it == found.end()) {
        error = "The selected Fobos SDR is not connected";
        return false;
    }
    if (fobos_rx_open(&m_dev, uint32_t(it - found.begin())) != FOBOS_ERR_OK) {
        m_dev = nullptr;
#if defined(_WIN32)
        error = "Cannot open the Fobos SDR: install its driver in the settings, and close the other programs that use it";
#else
        error = "Cannot open the Fobos SDR: it is in use by another program, or the USB permissions are missing (see the README)";
#endif
        return false;
    }
#endif
    const auto& rates = caps().rates;
    const auto rate = std::find_if(rates.begin(), rates.end() - 1, [&](double r) { return r >= c.sampleRate * 0.999; });
    if (fobos_rx_set_samplerate(m_dev, *rate, &m_rate) != FOBOS_ERR_OK) {
        error = "The Fobos SDR does not take this sample rate";
        close();
        return false;
    }
    if (!setFrequency(c.frequencyHz)) {
        error = "The Fobos SDR cannot be tuned to this frequency";
        close();
        return false;
    }
    setGain(c.gainDb, c.gain2Db);
    return true;
}

void FobosSource::close()
{
    stopRx();
    if (m_dev) {
        fobos_rx_close(m_dev);
        m_dev = nullptr;
#if defined(__ANDROID__)
        android::closeUsbRadio(m_fd);
#endif
    }
}

void FobosSource::callback(float* samples, uint32_t count, void* context)
{
    auto* self = static_cast<FobosSource*>(context);
    // 14 bits, which the library brings to a quarter of the full scale
    for (uint32_t i = 0; i < count * 2; i++)
        samples[i] *= 4.0f;
    self->m_lost = fobos_rx_get_failures(self->m_dev);
    self->m_handler(reinterpret_cast<const std::complex<float>*>(samples), count);
}

bool FobosSource::startRx(Samples handler, std::string& error)
{
    if (!m_dev) {
        error = "The Fobos SDR does not start";
        return false;
    }
    m_handler = std::move(handler);
    m_lost = 0;
    m_streaming = true;
    m_thread = std::thread([this] {
        setThreadName("rx-fobos");
        raiseThreadPriority();
        // 4 ms at 8 Msps, 32 blocks: Linux gives 16 MB to all the USB requests
        const uint32_t block = m_rate > 12e6 ? 65536 : 32768;
        fobos_rx_read_async(m_dev, &FobosSource::callback, this, 32, block);
        m_streaming = false; // stopped, or unplugged
    });
    return true;
}

void FobosSource::stopRx()
{
    if (!m_thread.joinable())
        return;
    while (m_streaming) {
        fobos_rx_cancel_async(m_dev);
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    m_thread.join();
}

bool FobosSource::setFrequency(double hz)
{
    return m_dev && hz >= caps().minHz && hz <= caps().maxHz && fobos_rx_set_frequency(m_dev, hz, nullptr) == FOBOS_ERR_OK;
}

void FobosSource::setGain(double vga, double lna)
{
    if (!m_dev)
        return;
    fobos_rx_set_lna_gain(m_dev, unsigned(std::clamp(std::lround(lna), 0L, 3L)));
    fobos_rx_set_vga_gain(m_dev, unsigned(std::clamp(std::lround(vga), 0L, 31L)));
}

} // namespace sdr4atv
