// SPDX-License-Identifier: GPL-3.0-or-later
#include "LimeSink.h"
#include "../core/ThreadUtil.h"
#include "../core/TsFifo.h"
#include "LimeDevice.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <vector>

namespace sdr4atv {

LimeSink::~LimeSink() { close(); }

static unsigned gainStep(double db) { return unsigned(std::clamp(std::lround(db), 0L, 73L)); }

bool LimeSink::open(const RadioConfig& c, const std::atomic<bool>& abort, std::string& error)
{
    close();
    m_device = LimeDevice::acquire(m_serial, abort, error);
    if (!m_device)
        return false;
    if (m_device->transmitting.exchange(true)) {
        error = "This LimeSDR is already transmitting";
        m_device.reset();
        return false;
    }
    LimeDevice::Path p;
    p.frequencyHz = double(c.frequencyHz);
    p.sampleRate = c.sampleRate;
    p.filterHz = std::max(5e6, c.occupiedHz * 1.3);
    p.gainDb = gainStep(c.gainDb);
    if (!m_device->enable(true, p, error)) {
        close();
        return false;
    }
    m_device->calibrate(true, p.filterHz); // carrier leakage and mirror
    m_device->setGain(true, 0);            // silent until the first samples
    m_rate = m_device->sampleRate();
    if (std::fabs(m_rate - c.sampleRate) > std::max(2.0, c.sampleRate * 2e-6)) {
        error = "The LimeSDR does not run at this sample rate";
        close();
        return false;
    }
    m_gain = c.gainDb;
    return true;
}

void LimeSink::close()
{
    stopTx();
    if (m_device) {
        m_device->disable(true);
        m_device->transmitting = false;
    }
    m_device.reset();
}

bool LimeSink::startTx(IqRing* ring, std::string& error)
{
    if (!m_device) {
        error = "The LimeSDR is not open";
        return false;
    }
    m_ring = ring;
    m_stop = false;
    m_live = false;
    m_underruns = 0;
    m_streaming = true;
    m_thread = std::thread(&LimeSink::run, this);
    return true;
}

void LimeSink::stopTx()
{
    m_stop = true;
    if (m_thread.joinable())
        m_thread.join();
    m_streaming = false;
    m_ring = nullptr;
}

void LimeSink::run()
{
    setThreadName("tx-lime");
    raiseThreadPriority();
    const LimeApi& api = m_device->api();
    LmsStream stream{};
    stream.isTx = true;
    stream.channel = 0;
    stream.fifoSize = uint32_t(std::clamp(m_rate * 0.15, 65536.0, 4194304.0));
    stream.throughputVsLatency = 0.8f;
    stream.dataFmt = 1; // int16
    stream.linkFmt = 2; // 12 bits
    const auto fail = [&](const std::string& text) {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_notice = "The LimeSDR stopped: " + text;
        m_streaming = false;
    };
    if (api.SetupStream(m_device->handle(), &stream) != 0) {
        fail(m_device->errorText("transmit stream"));
        return;
    }
    if (api.StartStream(&stream) != 0) {
        fail(m_device->errorText("transmit stream"));
        api.DestroyStream(m_device->handle(), &stream);
        return;
    }
    const size_t samples = std::max<size_t>(4096, size_t(m_rate * 0.01));
    std::vector<int8_t> buf(samples * 4);
    const LmsStreamMeta meta{ 0, false, false };
    auto last = std::chrono::steady_clock::now();
    size_t sent = 0;
    while (!m_stop) {
        size_t got = m_ring->read(buf.data(), buf.size());
        // the FIFO of the library holds 150 ms: wait a little before a gap
        for (int i = 0; got < buf.size() && !m_stop && i < 50; i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            got += m_ring->read(buf.data() + got, buf.size() - got);
        }
        if (got < buf.size()) {
            std::memset(buf.data() + got, 0, buf.size() - got);
            if (!m_stop)
                m_underruns++;
        }
        const int r = api.SendStream(&stream, buf.data(), samples, &meta, 1000);
        if (r < int(samples)) {
            fail(m_device->errorText("no samples taken any more (disconnected?)"));
            break;
        }
        sent += samples;
        if (!m_live && double(sent) > m_rate * 0.05) {
            m_device->setGain(true, gainStep(m_gain));
            m_live = true;
        }
        const auto now = std::chrono::steady_clock::now();
        if (now - last > std::chrono::milliseconds(500)) {
            last = now;
            LmsStreamStatus s{};
            if (api.GetStreamStatus(&stream, &s) == 0 && m_live)
                m_underruns += s.underrun + s.droppedPackets;
        }
    }
    m_live = false;
    m_device->setGain(true, 0); // muted before the samples stop
    api.StopStream(&stream);
    api.DestroyStream(m_device->handle(), &stream);
    m_streaming = false;
}

void LimeSink::setGain(double db)
{
    m_gain = db;
    if (m_live && m_device)
        m_device->setGain(true, gainStep(db));
}

std::string LimeSink::notice() const
{
    std::lock_guard<std::mutex> lk(m_mutex);
    return m_notice;
}

} // namespace sdr4atv
