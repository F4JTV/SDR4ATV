// SPDX-License-Identifier: GPL-3.0-or-later
#include "HackRfSource.h"
#include "../radio/SampleConvert.h"

#include <libhackrf/hackrf.h>

#include <algorithm>
#include <cmath>

namespace sdr4atv {

const RxRadioCaps& HackRfSource::caps()
{
    // 2 Msps is the lowest rate; below 8 Msps the analogue filter (1.75 MHz at
    // least) does not remove everything that folds back, which matters next
    // to strong signals.
    static const RxRadioCaps c{ { 2e6, 4e6, 8e6, 10e6, 12.5e6, 16e6, 20e6 }, 1e6, 6e9, 0.8, true };
    return c;
}

bool HackRfSource::open(const RxRadioConfig& c, const std::atomic<bool>& abort, std::string& error)
{
    close();
    if (!m_dev.open(m_serial, abort, error))
        return false;
    const auto check = [&](const char* what, int r) {
        if (r == HACKRF_SUCCESS)
            return true;
        error = hackRfError(what, r);
        return false;
    };
    const double filter = c.filterHz > 0.0 ? c.filterHz : c.sampleRate * 0.9;
    const uint32_t bw = hackrf_compute_baseband_filter_bw(uint32_t(std::max(1.75e6, filter)));
    m_rate = c.sampleRate;
    const bool ok = check("hackrf_set_sample_rate", hackrf_set_sample_rate(m_dev.get(), c.sampleRate)) &&
                    check("hackrf_set_baseband_filter_bandwidth", hackrf_set_baseband_filter_bandwidth(m_dev.get(), bw)) &&
                    check("hackrf_set_freq", hackrf_set_freq(m_dev.get(), uint64_t(std::llround(c.frequencyHz)))) &&
                    check("hackrf_set_amp_enable", hackrf_set_amp_enable(m_dev.get(), c.amp ? 1 : 0)) &&
                    check("hackrf_set_antenna_enable", hackrf_set_antenna_enable(m_dev.get(), c.biasTee ? 1 : 0));
    if (!ok) {
        close();
        return false;
    }
    setGain(c.gainDb, c.gain2Db);
    return true;
}

void HackRfSource::close()
{
    stopRx();
    if (m_dev) {
        hackrf_set_antenna_enable(m_dev.get(), 0);
        hackrf_set_amp_enable(m_dev.get(), 0);
        m_dev.close();
    }
}

struct HackRfRxCallback {
    static int rx(hackrf_transfer* t)
    {
        auto* self = static_cast<HackRfSource*>(t->rx_ctx);
        const size_t n = size_t(t->valid_length) / 2;
        self->m_buffer.resize(n);
        convertS8(reinterpret_cast<const int8_t*>(t->buffer), self->m_buffer.data(), n);
        self->m_handler(self->m_buffer.data(), n);
        return 0;
    }
};

bool HackRfSource::startRx(Samples handler, std::string& error)
{
    if (!m_dev) {
        error = "The HackRF is not open";
        return false;
    }
    m_handler = std::move(handler);
    const int r = hackrf_start_rx(m_dev.get(), &HackRfRxCallback::rx, this);
    if (r != HACKRF_SUCCESS) {
        error = hackRfError("hackrf_start_rx", r);
        return false;
    }
    m_rx = true;
    return true;
}

void HackRfSource::stopRx()
{
    if (m_dev && m_rx) {
        hackrf_stop_rx(m_dev.get());
        m_rx = false;
    }
}

bool HackRfSource::setFrequency(double hz)
{
    return m_dev && hackrf_set_freq(m_dev.get(), uint64_t(std::llround(hz))) == HACKRF_SUCCESS;
}

void HackRfSource::setGain(double lna, double vga)
{
    if (!m_dev)
        return;
    hackrf_set_lna_gain(m_dev.get(), uint32_t(std::clamp(std::lround(lna / 8.0) * 8, 0L, 40L)));
    hackrf_set_vga_gain(m_dev.get(), uint32_t(std::clamp(std::lround(vga / 2.0) * 2, 0L, 62L)));
}

void HackRfSource::setAmp(bool on)
{
    if (m_dev)
        hackrf_set_amp_enable(m_dev.get(), on ? 1 : 0);
}

bool HackRfSource::streaming() const
{
    return m_dev && m_rx && hackrf_is_streaming(m_dev.get()) == HACKRF_TRUE;
}

} // namespace sdr4atv
