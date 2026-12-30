// SPDX-License-Identifier: GPL-3.0-or-later
#include "PlutoSink.h"
#include "PlutoDevice.h"
#include "../core/ThreadUtil.h"
#include "../core/TsFifo.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace sdr4atv {

PlutoSink::PlutoSink(PlutoTarget target) : m_target(std::move(target)) {}

PlutoSink::~PlutoSink() { close(); }

// ------------------------------------------------------------------ settings

bool PlutoSink::open(const RadioConfig& config, const std::atomic<bool>& abort, std::string& error)
{
    close();
    m_device = PlutoDevice::acquire(m_target, abort, error);
    if (!m_device)
        return false;
    if (m_device->transmitting.exchange(true)) {
        error = "This Pluto is already transmitting";
        m_device.reset();
        return false;
    }
    m_stream = m_device->openStream(abort, error);
    if (m_stream && configure(config, error))
        return true;
    close();
    return false;
}

void PlutoSink::close()
{
    stopTx();
    m_stream.reset();
    if (m_device)
        m_device->transmitting = false;
    m_device.reset();
}

bool PlutoSink::applyGain(double db, std::string& error)
{
    const IioDevice* phy = m_device->phy();
    db = std::min(kMaxGainDb, std::max(kMinGainDb, std::round(db * 4.0) / 4.0));
    bool ok = false;
    for (const auto& c : phy->channels) {
        // Pluto+: the second transmitter, muted together with the first one,
        // stays silent
        const bool first = c.id == "voltage0";
        if (!c.output || !c.has("hardwaregain") || (!first && db > kMinGainDb))
            continue;
        if (!m_device->control().write(*phy, &c, "hardwaregain", PlutoDevice::number(first ? db : kMinGainDb, 6), error))
            return false;
        ok |= first;
    }
    if (!ok)
        error = "This device is not a Pluto (no AD936x transceiver)";
    return ok;
}

bool PlutoSink::configure(const RadioConfig& config, std::string& error)
{
    const IioDevice* phy = m_device->phy();
    const IioDevice* dac = m_device->context().device(kPlutoDac);
    const IioChannel* tx = phy ? phy->channel("voltage0", true) : nullptr;
    const IioChannel* lo = m_device->lo(true);
    if (!phy || !dac || !tx || !lo) {
        error = "This device is not a Pluto (no AD936x transceiver)";
        return false;
    }
    double minHz = 0.0, maxHz = 0.0;
    m_device->frequencyRange(true, minHz, maxHz);
    if (double(config.frequencyHz) < minHz || double(config.frequencyHz) > maxHz) {
        error = "This Pluto transmits from " + PlutoDevice::megahertz(minHz) + " to " + PlutoDevice::megahertz(maxHz) + ", not on " +
                PlutoDevice::megahertz(double(config.frequencyHz));
        return false;
    }
    m_gain = config.gainDb;
    // Silent until the first samples have arrived
    if (!applyGain(kMinGainDb, error))
        return false;

    std::string mode, ignored;
    if (phy->has("ensm_mode") && m_device->control().read(*phy, nullptr, "ensm_mode", mode, ignored) && mode != "fdd" &&
        !m_device->control().write(*phy, nullptr, "ensm_mode", "fdd", error))
        return false;

    const long rate = std::lround(config.sampleRate);
    if (!m_device->setSampleRate(rate, error))
        return false;
    std::string text;
    // Analogue low-pass filter: a little wider than the signal, for a flat top
    const double band = std::min(20e6, std::max(200e3, config.occupiedHz * 1.15));
    if (!m_device->control().write(*phy, tx, "rf_bandwidth", PlutoDevice::number(band, 0), error))
        return false;
    if (lo->has("powerdown") && !m_device->control().write(*phy, lo, "powerdown", "0", error))
        return false;
    if (!m_device->control().write(*phy, lo, "frequency", std::to_string(config.frequencyHz), error))
        return false;

    // Converter side: samples at the full rate, no test tones
    const IioChannel* dacI = dac->channel("voltage0", true);
    const IioChannel* dacQ = dac->channel("voltage1", true);
    if (!dacI || !dacQ || dacI->scanIndex < 0 || dacQ->scanIndex < 0) {
        error = "The firmware of this Pluto has no transmit buffer";
        return false;
    }
    if (dacI->has("sampling_frequency") &&
        !m_device->control().write(*dac, dacI, "sampling_frequency", std::to_string(rate), ignored)) {
        // Not adjustable in every firmware: it must then be the full rate
        if (m_device->control().read(*dac, dacI, "sampling_frequency", text, ignored) &&
            std::labs(std::atol(text.c_str()) - rate) > 2) {
            error = "The converter of the Pluto runs at another sample rate (" + text + ")";
            return false;
        }
    }
    for (const auto& c : dac->channels)
        if (c.output && c.id.compare(0, 10, "altvoltage") == 0) {
            if (c.has("scale"))
                m_device->control().write(*dac, &c, "scale", "0.000000", ignored);
            if (c.has("raw"))
                m_device->control().write(*dac, &c, "raw", "0", ignored);
        }
    // about 25 ms per buffer
    m_rate = double(rate);
    m_bufferSamples = std::max<size_t>(4096, size_t(std::ceil(m_rate * 0.025 / 1024.0)) * 1024);
    return true;
}

// -------------------------------------------------------------- transmission

namespace {
constexpr int kDeviceBuffers = 8;
// Status register of the converter core: bit 0 is set, until it is written
// back, when the converter had no samples.
constexpr uint32_t kDacStatus = 0x80000088;
} // namespace

bool PlutoSink::startTx(IqRing* ring, std::string& error)
{
    if (!m_stream || !m_device) {
        error = "Pluto not open";
        return false;
    }
    const IioDevice* dac = m_device->context().device(kPlutoDac);
    std::string ignored;
    m_stream->setBufferCount(*dac, kDeviceBuffers, ignored); // optional: four otherwise
    if (!m_stream->openBuffer(*dac, { dac->channel("voltage0", true), dac->channel("voltage1", true) },
                              m_bufferSamples, error)) {
        if (error.find("in use") != std::string::npos)
            error = "Another program is transmitting with this Pluto";
        return false;
    }
    m_ring = ring;
    m_stop = false;
    m_flowing = false;
    m_underruns = 0;
    m_bytes = 0;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_muted = m_streamDone = m_controlDone = false;
        m_notice.clear();
    }
    m_streaming = true;
    m_streamThread = std::thread(&PlutoSink::streamThread, this);
    m_controlThread = std::thread(&PlutoSink::controlThread, this);
    return true;
}

void PlutoSink::streamThread()
{
    setThreadName("dvb-pluto");
    raiseThreadPriority();
    using clock = std::chrono::steady_clock;
    const IioDevice* dac = m_device->context().device(kPlutoDac);
    const size_t want = m_bufferSamples * 4;
    std::vector<int8_t> buffer(want);
    const auto patience = std::chrono::duration<double>(double(m_bufferSamples) / m_rate * (kDeviceBuffers / 2));
    int sent = 0;
    std::string error;
    bool ok = true;
    while (ok) {
        {
            std::lock_guard<std::mutex> lk(m_mutex);
            if (m_muted || m_controlDone)
                break;
        }
        // The device holds several buffers in reserve: a late one is not a
        // gap yet. Silence is only sent when the reserve melts.
        size_t got = m_ring->read(buffer.data(), want);
        const auto since = clock::now();
        while (got < want && !m_stop && clock::now() - since < patience) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            got += m_ring->read(buffer.data() + got, want - got);
        }
        if (got < want) {
            std::memset(buffer.data() + got, 0, want - got);
            if (!m_stop)
                m_underruns++;
        }
        ok = m_stream->writeBuffer(*dac, buffer.data(), want, error);
        if (ok) {
            m_bytes += want;
            if (++sent == 2) {
                m_flowing = true;
                m_wake.notify_all();
            }
        }
    }
    if (ok) {
        m_stream->closeBuffer(*dac, error);
    } else if (!m_stop) {
        setNotice("The Pluto stopped: " + error);
    }
    m_streaming = false;
    std::lock_guard<std::mutex> lk(m_mutex);
    m_streamDone = true;
    m_wake.notify_all();
}

void PlutoSink::controlThread()
{
    setThreadName("dvb-plutoctl");
    using clock = std::chrono::steady_clock;
    const IioDevice* dac = m_device->context().device(kPlutoDac);
    bool registers = dac->hasDebug("direct_reg_access");
    std::string error;
    double applied = kMinGainDb;
    bool status = false; // the status register was cleared once
    auto last = clock::now(), started = last;
    uint64_t lastBytes = 0;
    double goodSeconds = 0.0;
    int gaps = 0;
    auto gapsSince = last; // start and byte count of a series of gaps
    uint64_t gapsBytes = 0;
    while (!m_stop && m_streaming) {
        {
            std::unique_lock<std::mutex> lk(m_mutex);
            m_wake.wait_for(lk, std::chrono::milliseconds(m_flowing ? 50 : 5));
        }
        if (m_stop || !m_flowing)
            continue;
        const double wanted = m_gain;
        if (wanted != applied) {
            if (applied == kMinGainDb)
                started = clock::now();
            if (!applyGain(wanted, error)) {
                setNotice("The Pluto stopped: " + error);
                break;
            }
            applied = wanted;
        }
        const auto now = clock::now();
        const double span = std::chrono::duration<double>(now - last).count();
        if (span < (registers ? 0.2 : 1.0))
            continue;
        const uint64_t bytes = m_bytes;
        const double speed = double(bytes - lastBytes) / span;
        const bool startUp = now - started < std::chrono::milliseconds(400);
        last = now;
        lastBytes = bytes;
        // Did the converter run dry since the last look?
        uint32_t flags = 0;
        bool dry = false;
        if (!registers) {
            dry = !startUp && speed < 0.95 * m_rate * 4.0; // all that is left to go by
        } else if (m_device->control().readRegister(*dac, kDacStatus, flags, error)) {
            if (flags & 1) {
                m_device->control().writeRegister(*dac, kDacStatus, flags, error);
                dry = status && !startUp;
            }
            status = true;
        } else {
            registers = false;
        }
        if (dry) {
            m_underruns++;
            if (gaps++ == 0) {
                gapsSince = now;
                gapsBytes = bytes;
            }
            goodSeconds = 0.0;
        } else {
            goodSeconds += span;
            if (goodSeconds > 3.0 && gaps > 0) {
                gaps = 0;
                setNotice({});
            }
        }
        const double gapsSeconds = std::chrono::duration<double>(now - gapsSince).count();
        // Gaps although samples are waiting: the link is the bottleneck
        if (gaps >= (registers ? 5 : 2) && gapsSeconds > 0.9 && m_ring->size() > m_ring->capacity() / 2) {
            char text[160];
            std::snprintf(text, sizeof(text),
                          "The link to the Pluto is too slow for this mode: %.1f MB/s instead of %.1f",
                          double(bytes - gapsBytes) / gapsSeconds / 1e6, m_rate * 4.0 / 1e6);
            setNotice(text);
        }
    }
    // Muted before the samples stop
    const bool muted = applyGain(kMinGainDb, error);
    std::lock_guard<std::mutex> lk(m_mutex);
    m_muted = muted;
    m_controlDone = true;
    m_wake.notify_all();
}

void PlutoSink::stopTx()
{
    if (!m_streamThread.joinable())
        return;
    m_stop = true;
    m_wake.notify_all();
    // A device that does not answer any more must not block the caller
    {
        std::unique_lock<std::mutex> lk(m_mutex);
        m_wake.wait_for(lk, std::chrono::milliseconds(1500), [this] { return m_controlDone; });
        if (!m_controlDone) {
            m_device->control().abort();
            m_stream->abort();
        }
        m_wake.wait_for(lk, std::chrono::milliseconds(1500), [this] { return m_streamDone; });
        if (!m_streamDone)
            m_stream->abort();
    }
    m_controlThread.join();
    m_streamThread.join();
    m_streaming = false;
    m_ring = nullptr;
}

void PlutoSink::setNotice(const std::string& text)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    m_notice = text;
}

std::string PlutoSink::notice() const
{
    std::lock_guard<std::mutex> lk(m_mutex);
    return m_notice;
}

} // namespace sdr4atv
