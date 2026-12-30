// SPDX-License-Identifier: GPL-3.0-or-later
#include "BladeRfSink.h"
#include "../core/ThreadUtil.h"
#include "../core/TsFifo.h"
#include "BladeRfDevice.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <vector>

namespace sdr4atv {

constexpr double kSilent = -1000.0; // the least that the bladeRF can do

BladeRfSink::~BladeRfSink() { close(); }

bool BladeRfSink::open(const RadioConfig& c, const std::atomic<bool>&, std::string& error)
{
    close();
    m_device = BladeRfDevice::acquire(m_serial, error);
    if (!m_device)
        return false;
    if (m_device->transmitting.exchange(true)) {
        error = "This bladeRF is already transmitting";
        m_device.reset();
        return false;
    }
    if (!m_device->setFrequency(true, double(c.frequencyHz))) {
        error = "This bladeRF cannot transmit on this frequency";
        close();
        return false;
    }
    m_device->setGain(true, kSilent); // until the first samples
    if (!m_device->setSampleRate(true, c.sampleRate, error)) {
        close();
        return false;
    }
    m_rate = m_device->sampleRate(true);
    if (std::fabs(m_rate - c.sampleRate) > std::max(2.0, c.sampleRate * 2e-6)) {
        error = "The bladeRF does not run at this sample rate";
        close();
        return false;
    }
    m_device->setBandwidth(true, std::max(1.5e6, c.occupiedHz * 1.3));
    m_gain = c.gainDb;
    return true;
}

void BladeRfSink::close()
{
    stopTx();
    if (m_device)
        m_device->transmitting = false;
    m_device.reset();
}

bool BladeRfSink::startTx(IqRing* ring, std::string& error)
{
    if (!m_device) {
        error = "The bladeRF does not answer";
        return false;
    }
    int e = m_device->configure(true);
    if (e == 0)
        e = m_device->api().enable_module(m_device->handle(), BladeRfTx1, true);
    if (e != 0) {
        error = std::string("The bladeRF does not start: ") + m_device->api().strerror(e);
        return false;
    }
    m_ring = ring;
    m_stop = false;
    m_live = false;
    m_underruns = 0;
    tell({});
    m_streaming = true;
    m_thread = std::thread(&BladeRfSink::run, this);
    return true;
}

void BladeRfSink::stopTx()
{
    if (!m_thread.joinable())
        return;
    m_stop = true;
    m_thread.join();
    m_device->api().enable_module(m_device->handle(), BladeRfTx1, false);
    m_ring = nullptr;
}

void BladeRfSink::run()
{
    using Clock = std::chrono::steady_clock;
    setThreadName("tx-bladerf");
    raiseThreadPriority();
    const BladeRfApi& api = m_device->api();
    const unsigned block = m_device->blockSamples(true);
    std::vector<int8_t> buf(size_t(block) * 4);
    BladeRfMetadata meta{};
    meta.flags = kBladeRfTxBurstStart | kBladeRfTxNow; // one burst from here to the end
    uint64_t sent = 0;
    // The bladeRF does not say when it has nothing left to transmit: compare
    // what it has taken with the clock, from the moment when its buffers (32
    // blocks, 0.1 s or more) are full. Once it lacks as much, they are empty.
    const double queue = 32.0 * block;
    double taken = 0.0;
    auto since = Clock::now();
    int late = 0;
    bool failed = false;
    while (!m_stop) {
        size_t got = m_ring->read(buf.data(), buf.size());
        // the buffers of the library go on meanwhile: wait a little before a gap
        for (int i = 0; got < buf.size() && !m_stop && i < 50; i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            got += m_ring->read(buf.data() + got, buf.size() - got);
        }
        if (got < buf.size()) {
            std::memset(buf.data() + got, 0, buf.size() - got);
            if (!m_stop)
                m_underruns++;
        }
        if (const int e = api.sync_tx(m_device->handle(), buf.data(), block, &meta, 1000)) {
            tell(std::string("The bladeRF stopped: ") + api.strerror(e));
            failed = true;
            break;
        }
        meta.flags = 0;
        sent += block;
        if (!m_live && double(sent) > m_rate * 0.05) {
            m_device->setGain(true, m_gain);
            m_live = true;
        }
        const auto now = Clock::now();
        taken += block;
        const double lack = std::chrono::duration<double>(now - since).count() * m_rate - taken;
        if (lack > queue) {
            m_underruns++;
            if (++late == 3 && api.device_speed(m_device->handle()) == BladeRfSpeedHigh)
                tell("The bladeRF is too slow for this mode on a USB 2 port: use a USB 3 port");
        }
        if (double(sent) <= queue || lack > queue || lack < 0.0) {
            since = now;
            taken = 0.0;
        }
    }
    m_live = false;
    m_device->setGain(true, kSilent); // muted before the samples stop
    if (!failed) {
        std::memset(buf.data(), 0, buf.size());
        meta.flags = sent ? kBladeRfTxBurstEnd : kBladeRfTxBurstStart | kBladeRfTxNow | kBladeRfTxBurstEnd;
        api.sync_tx(m_device->handle(), buf.data(), block, &meta, 500);
    }
    m_streaming = false;
}

void BladeRfSink::setGain(double db)
{
    m_gain = db;
    if (m_live && m_device)
        m_device->setGain(true, db);
}

void BladeRfSink::tell(const std::string& text)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    m_notice = text;
}

std::string BladeRfSink::notice() const
{
    std::lock_guard<std::mutex> lk(m_mutex);
    return m_notice;
}

} // namespace sdr4atv
