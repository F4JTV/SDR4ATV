// SPDX-License-Identifier: GPL-3.0-or-later
#include "BladeRfSource.h"
#include "../core/ThreadUtil.h"
#include "../radio/SampleConvert.h"
#include "BladeRfDevice.h"

#include <algorithm>
#include <chrono>

namespace sdr4atv {

const RxRadioCaps& BladeRfSource::caps()
{
    // of the 2.0 micro; the first ones start at 300 MHz and end at 3.8 GHz
    static const RxRadioCaps c{ { 2.5e6, 4e6, 6e6, 8e6, 10e6, 15e6, 20e6 }, 70e6, 6000e6, 0.8, true };
    return c;
}

BladeRfSource::~BladeRfSource() { close(); }

double BladeRfSource::sampleRate() const { return m_device ? m_device->sampleRate(false) : 0.0; }

bool BladeRfSource::open(const RxRadioConfig& c, const std::atomic<bool>&, std::string& error)
{
    close();
    m_device = BladeRfDevice::acquire(m_serial, error);
    if (!m_device)
        return false;
    if (!setFrequency(c.frequencyHz)) {
        error = "This bladeRF cannot be tuned to this frequency";
        close();
        return false;
    }
    if (!m_device->setSampleRate(false, c.sampleRate, error)) {
        close();
        return false;
    }
    m_device->setBandwidth(false, sampleRate() * caps().usable);
    m_bias = c.biasTee;
    if (m_bias)
        m_device->api().set_bias_tee(m_device->handle(), BladeRfRx1, true); // the 2.0 micro only
    m_agc = m_noAgc = false;
    setGain(c.gainDb, 0.0);
    setAgc(c.agc);
    return true;
}

void BladeRfSource::close()
{
    stopRx();
    if (m_device && m_bias)
        m_device->api().set_bias_tee(m_device->handle(), BladeRfRx1, false);
    m_bias = false;
    m_device.reset();
}

bool BladeRfSource::startRx(Samples handler, std::string& error)
{
    if (!m_device) {
        error = "The bladeRF does not answer";
        return false;
    }
    m_handler = std::move(handler);
    m_lost = 0;
    if (!m_device->startReceiver(error))
        return false;
    m_stop = false;
    m_streaming = true;
    m_thread = std::thread(&BladeRfSource::receive, this);
    return true;
}

void BladeRfSource::receive()
{
    setThreadName("rx-bladerf");
    raiseThreadPriority();
    const BladeRfApi& api = m_device->api();
    std::vector<int16_t> raw;
    std::vector<std::complex<float>> samples;
    unsigned start = 0, block = 0; // which start of the stream this is, and its blocks
    uint64_t next = 0;             // number of the sample that should come
    int silent = 0;
    while (!m_stop) {
        while (m_device->pauseWanted && !m_stop)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        BladeRfMetadata meta{};
        meta.flags = kBladeRfRxNow;
        int e = 0;
        {
            std::lock_guard<std::mutex> lk(m_device->receiving);
            if (start != m_device->receiverStarts) {
                start = m_device->receiverStarts;
                block = m_device->blockSamples(false);
                raw.resize(size_t(block) * 2);
                samples.resize(block);
                next = 0;
            }
            e = api.sync_rx(m_device->handle(), raw.data(), block, &meta, 500);
        }
        if (e == BladeRfErrTimeout && ++silent < 4)
            continue;
        if (e != 0)
            break; // unplugged
        silent = 0;
        const unsigned n = std::min(meta.actualCount, block);
        if (next && meta.timestamp > next)
            m_lost += meta.timestamp - next;
        next = meta.timestamp + n;
        convertS16(raw.data(), samples.data(), n, 2048.0f);
        m_handler(samples.data(), n);
    }
    m_streaming = false;
}

void BladeRfSource::stopRx()
{
    if (!m_thread.joinable())
        return;
    m_stop = true;
    m_thread.join();
    m_device->stopReceiver();
}

bool BladeRfSource::setFrequency(double hz) { return m_device && m_device->setFrequency(false, hz); }

void BladeRfSource::setGain(double db, double)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    m_gain = db;
    if (!m_device || m_agc)
        return;
    m_device->api().set_gain_mode(m_device->handle(), BladeRfRx1, BladeRfGainManual);
    m_device->setGain(false, db);
}

void BladeRfSource::setAgc(bool on)
{
    if (on == m_agc)
        return;
    // the first bladeRF have none without a calibration table
    m_noAgc = on && m_device &&
              m_device->api().set_gain_mode(m_device->handle(), BladeRfRx1, BladeRfGainAutomatic) != 0;
    m_agc = on && !m_noAgc;
    if (!m_agc)
        setGain(m_gain, 0.0);
}

std::string BladeRfSource::notice() const
{
    return m_noAgc ? "This bladeRF has no automatic gain: set the gain yourself" : "";
}

} // namespace sdr4atv
