// SPDX-License-Identifier: GPL-3.0-or-later
#include "PlutoSource.h"
#include "../core/ThreadUtil.h"
#include "../radio/SampleConvert.h"
#include "PlutoDevice.h"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace sdr4atv {

namespace {
constexpr int kDeviceBuffers = 8;
// Status register of the converter core: bit 2 is set, until it is written
// back, when samples were lost.
constexpr uint32_t kAdcStatus = 0x80000088;
constexpr float kFullScale = 2048.0f; // 12 bits
} // namespace

const RxRadioCaps& PlutoSource::caps(bool network)
{
    // 4 bytes per sample: see AppController::linkHint for what the links carry
    static const RxRadioCaps usb{ { 1e6, 2e6, 3e6, 4e6, 5e6, 6e6 }, 325e6, 3800e6, 0.85, true };
    static const RxRadioCaps net{ { 1e6, 2e6, 3e6, 4e6, 5e6, 6e6, 8e6, 10e6, 12.5e6, 16e6 }, 325e6, 3800e6, 0.85, true };
    return network ? net : usb;
}

PlutoSource::PlutoSource(PlutoTarget target) : m_target(std::move(target)) {}
PlutoSource::~PlutoSource() { close(); }

double PlutoSource::sampleRate() const { return m_device ? m_device->sampleRate() : 0.0; }

bool PlutoSource::open(const RxRadioConfig& config, const std::atomic<bool>& abort, std::string& error)
{
    close();
    m_device = PlutoDevice::acquire(m_target, abort, error);
    if (!m_device)
        return false;
    m_stream = m_device->openStream(abort, error);
    if (m_stream && configure(config, error))
        return true;
    close();
    return false;
}

void PlutoSource::close()
{
    stopRx();
    m_stream.reset();
    m_device.reset();
}

bool PlutoSource::configure(const RxRadioConfig& c, std::string& error)
{
    IioClient& control = m_device->control();
    const IioDevice* phy = m_device->phy();
    const IioDevice* adc = m_device->context().device(kPlutoAdc);
    const IioChannel* rx = phy->channel("voltage0", false);
    const IioChannel* lo = m_device->lo(false);
    const IioChannel* adcI = adc ? adc->channel("voltage0", false) : nullptr;
    const IioChannel* adcQ = adc ? adc->channel("voltage1", false) : nullptr;
    if (!rx || !lo || !adcI || !adcQ || adcI->scanIndex < 0 || adcQ->scanIndex < 0) {
        error = "The firmware of this Pluto has no receive buffer";
        return false;
    }
    double minHz = 0.0, maxHz = 0.0;
    m_device->frequencyRange(false, minHz, maxHz);
    if (c.frequencyHz < minHz || c.frequencyHz > maxHz) {
        error = "This Pluto receives from " + PlutoDevice::megahertz(minHz) + " to " + PlutoDevice::megahertz(maxHz) +
                ", not on " + PlutoDevice::megahertz(c.frequencyHz);
        return false;
    }
    std::string mode, ignored;
    if (phy->has("ensm_mode") && control.read(*phy, nullptr, "ensm_mode", mode, ignored) && mode != "fdd" &&
        !control.write(*phy, nullptr, "ensm_mode", "fdd", error))
        return false;
    // Both directions run at the same rate: the transmitter decides
    if (!(m_device->transmitting && m_device->sampleRate() > 0.0) &&
        !m_device->setSampleRate(std::lround(c.sampleRate), error))
        return false;
    const double rate = m_device->sampleRate();
    const double band = std::clamp(c.filterHz > 0.0 ? c.filterHz : rate * 0.9, 200e3, 20e6);
    if (!control.write(*phy, rx, "rf_bandwidth", PlutoDevice::number(band, 0), error))
        return false;
    if (lo->has("powerdown") && !control.write(*phy, lo, "powerdown", "0", error))
        return false;
    if (!control.write(*phy, lo, "frequency", std::to_string(std::llround(c.frequencyHz)), error))
        return false;
    if (adcI->has("sampling_frequency"))
        control.write(*adc, adcI, "sampling_frequency", std::to_string(std::lround(rate)), ignored);
    m_frequency = c.frequencyHz;
    m_gain = c.gainDb;
    m_agc = c.agc;
    m_changed = true;
    // about 25 ms per buffer
    m_bufferSamples = std::max<size_t>(4096, size_t(std::ceil(rate * 0.025 / 1024.0)) * 1024);
    return true;
}

bool PlutoSource::startRx(Samples handler, std::string& error)
{
    if (!m_stream || !m_device) {
        error = "Pluto not open";
        return false;
    }
    const IioDevice* adc = m_device->context().device(kPlutoAdc);
    std::string ignored;
    m_stream->setBufferCount(*adc, kDeviceBuffers, ignored); // optional: four otherwise
    if (!m_stream->openBuffer(*adc, { adc->channel("voltage0", false), adc->channel("voltage1", false) },
                              m_bufferSamples, error)) {
        if (error.find("in use") != std::string::npos)
            error = "Another program is receiving with this Pluto";
        return false;
    }
    m_handler = std::move(handler);
    m_stop = false;
    m_overruns = 0;
    m_streaming = true;
    m_streamThread = std::thread(&PlutoSource::streamThread, this);
    m_controlThread = std::thread(&PlutoSource::controlThread, this);
    return true;
}

void PlutoSource::stopRx()
{
    m_stop = true;
    if (m_streamThread.joinable())
        m_streamThread.join(); // a device that does not answer: 5 s at most
    if (m_controlThread.joinable())
        m_controlThread.join();
    m_streaming = false;
}

void PlutoSource::streamThread()
{
    setThreadName("rx-pluto");
    raiseThreadPriority();
    const IioDevice* adc = m_device->context().device(kPlutoAdc);
    std::vector<int16_t> raw(m_bufferSamples * 2);
    std::vector<std::complex<float>> samples(m_bufferSamples);
    std::string error;
    bool ok = true;
    while (!m_stop && (ok = m_stream->readBuffer(*adc, raw.data(), raw.size() * 2, error))) {
        convertS16(raw.data(), samples.data(), m_bufferSamples, kFullScale);
        m_handler(samples.data(), m_bufferSamples);
    }
    if (ok) {
        m_stream->closeBuffer(*adc, error);
    } else if (!m_stop) {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_notice = "The Pluto stopped: " + error;
    }
    m_streaming = false;
}

void PlutoSource::controlThread()
{
    setThreadName("rx-plutoctl");
    IioClient& control = m_device->control();
    const IioDevice* phy = m_device->phy();
    const IioDevice* adc = m_device->context().device(kPlutoAdc);
    const IioChannel* rx = phy->channel("voltage0", false);
    const IioChannel* lo = m_device->lo(false);
    bool registers = adc->hasDebug("direct_reg_access");
    std::string error;
    double tuned = m_frequency;
    auto last = std::chrono::steady_clock::now();
    int looks = 0, losses = 0;
    while (!m_stop && m_streaming) {
        if (m_changed.exchange(false)) {
            const bool agc = m_agc;
            control.write(*phy, rx, "gain_control_mode", agc ? "slow_attack" : "manual", error);
            if (!agc)
                control.write(*phy, rx, "hardwaregain",
                              PlutoDevice::number(std::clamp(std::round(m_gain.load()), 0.0, 73.0), 6), error);
            const double f = m_frequency;
            if (f != tuned && control.write(*phy, lo, "frequency", std::to_string(std::llround(f)), error))
                tuned = f;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        const auto now = std::chrono::steady_clock::now();
        if (!registers || now - last < std::chrono::milliseconds(300))
            continue;
        last = now;
        uint32_t flags = 0;
        if (!control.readRegister(*adc, kAdcStatus, flags, error)) {
            registers = false;
            continue;
        }
        if (flags & 4) {
            control.writeRegister(*adc, kAdcStatus, flags, error);
            if (looks > 0) { // the first look only clears what was there before
                m_overruns++;
                losses++;
            }
        }
        if (++looks % 10 == 0) {
            std::lock_guard<std::mutex> lk(m_mutex);
            m_notice = losses >= 5 ? "The link to the Pluto is too slow for this span: reduce it" : "";
            losses = 0;
        }
    }
}

bool PlutoSource::setFrequency(double hz)
{
    m_frequency = hz;
    m_changed = true;
    return true;
}

void PlutoSource::setGain(double db, double)
{
    m_gain = db;
    m_changed = true;
}

void PlutoSource::setAgc(bool on)
{
    m_agc = on;
    m_changed = true;
}

std::string PlutoSource::notice() const
{
    std::lock_guard<std::mutex> lk(m_mutex);
    return m_notice;
}

} // namespace sdr4atv
