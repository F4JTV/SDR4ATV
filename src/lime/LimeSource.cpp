// SPDX-License-Identifier: GPL-3.0-or-later
#include "LimeSource.h"
#include "../core/ThreadUtil.h"
#include "LimeDevice.h"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace sdr4atv {

const RxRadioCaps& LimeSource::caps()
{
    static const RxRadioCaps c{ { 1e6, 2e6, 4e6, 5e6, 8e6, 10e6, 16e6, 20e6, 30e6 }, 10e6, 3.8e9, 0.85, true };
    return c;
}

LimeSource::~LimeSource() { close(); }

double LimeSource::sampleRate() const { return m_device ? m_device->sampleRate() : 0.0; }

bool LimeSource::open(const RxRadioConfig& c, const std::atomic<bool>& abort, std::string& error)
{
    close();
    m_device = LimeDevice::acquire(m_serial, abort, error);
    if (!m_device)
        return false;
    LimeDevice::Path p;
    p.frequencyHz = c.frequencyHz;
    // Both directions run at the same rate: the transmitter decides
    p.sampleRate = m_device->transmitting ? 0.0 : c.sampleRate;
    p.filterHz = c.filterHz > 0.0 ? c.filterHz : c.sampleRate;
    p.gainDb = unsigned(std::clamp(std::lround(c.gainDb), 0L, 73L));
    p.antenna = m_antenna;
    if (!m_device->enable(false, p, error)) {
        m_device.reset();
        return false;
    }
    if (!m_device->transmitting) // not essential: only mirrors and the DC peak
        m_device->calibrate(false, p.filterHz);
    return true;
}

void LimeSource::close()
{
    stopRx();
    if (m_device)
        m_device->disable(false);
    m_device.reset();
}

bool LimeSource::startRx(Samples handler, std::string& error)
{
    if (!m_device) {
        error = "The LimeSDR is not open";
        return false;
    }
    m_handler = std::move(handler);
    m_stop = false;
    m_overruns = 0;
    m_streaming = true;
    m_thread = std::thread(&LimeSource::run, this);
    return true;
}

void LimeSource::stopRx()
{
    m_stop = true;
    if (m_thread.joinable())
        m_thread.join();
    m_streaming = false;
}

void LimeSource::run()
{
    setThreadName("rx-lime");
    raiseThreadPriority();
    const LimeApi& api = m_device->api();
    LmsStream stream{};
    stream.isTx = false;
    stream.channel = 0;
    stream.fifoSize = 1024 * 1024;
    stream.throughputVsLatency = 0.8f;
    stream.dataFmt = 0; // float
    stream.linkFmt = 2; // 12 bits: all that the chip has, a quarter less on USB
    const auto fail = [&](const std::string& text) {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_notice = "The LimeSDR stopped: " + text;
        m_streaming = false;
    };
    if (api.SetupStream(m_device->handle(), &stream) != 0) {
        fail(m_device->errorText("receive stream"));
        return;
    }
    if (api.StartStream(&stream) != 0) {
        fail(m_device->errorText("receive stream"));
        api.DestroyStream(m_device->handle(), &stream);
        return;
    }
    m_device->setReceiveStream(&stream);
    std::vector<std::complex<float>> buf;
    auto lastStatus = std::chrono::steady_clock::now(), lastSamples = lastStatus;
    while (!m_stop) {
        buf.resize(std::max<size_t>(4096, size_t(m_device->sampleRate() * 0.01)));
        int got = 0;
        while (m_device->pauseWanted && !m_stop)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        {
            std::lock_guard<std::mutex> lk(m_device->receiving);
            got = api.RecvStream(&stream, buf.data(), buf.size(), nullptr, 100);
        }
        const auto now = std::chrono::steady_clock::now();
        if (got > 0) {
            lastSamples = now;
            m_handler(buf.data(), size_t(got));
        } else if (now - lastSamples > std::chrono::seconds(3)) {
            fail("no samples any more (disconnected?)");
            break;
        }
        if (now - lastStatus > std::chrono::milliseconds(500)) {
            lastStatus = now;
            LmsStreamStatus s{};
            if (api.GetStreamStatus(&stream, &s) == 0)
                m_overruns += s.overrun + s.droppedPackets;
        }
    }
    m_device->setReceiveStream(nullptr);
    api.StopStream(&stream);
    api.DestroyStream(m_device->handle(), &stream);
    m_streaming = false;
}

bool LimeSource::setFrequency(double hz) { return m_device && m_device->setFrequency(false, hz); }

void LimeSource::setGain(double db, double)
{
    if (m_device)
        m_device->setGain(false, unsigned(std::clamp(std::lround(db), 0L, 73L)));
}

std::string LimeSource::notice() const
{
    std::lock_guard<std::mutex> lk(m_mutex);
    return m_notice;
}

} // namespace sdr4atv
