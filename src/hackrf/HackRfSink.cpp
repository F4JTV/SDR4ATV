// SPDX-License-Identifier: GPL-3.0-or-later
#include "HackRfSink.h"
#include "../core/TsFifo.h"

#include <libhackrf/hackrf.h>

#include <cstring>

namespace sdr4atv {

HackRfSink::HackRfSink(std::string serial) : m_serial(std::move(serial)) {}

HackRfSink::~HackRfSink() { close(); }

bool HackRfSink::open(const RadioConfig& config, const std::atomic<bool>& abort, std::string& error)
{
    close();
    if (!m_dev.open(m_serial, abort, error))
        return false;
    if (configure(config, error))
        return true;
    close();
    return false;
}

void HackRfSink::close()
{
    stopTx();
    if (m_dev) {
        hackrf_set_amp_enable(m_dev.get(), 0);
        hackrf_set_txvga_gain(m_dev.get(), 0);
        m_dev.close();
    }
}

bool HackRfSink::configure(const RadioConfig& config, std::string& error)
{
    int r = hackrf_set_sample_rate(m_dev.get(), config.sampleRate);
    if (r != HACKRF_SUCCESS) {
        error = hackRfError("hackrf_set_sample_rate", r);
        return false;
    }
    const uint32_t bw = hackrf_compute_baseband_filter_bw(uint32_t(config.filterHz));
    r = hackrf_set_baseband_filter_bandwidth(m_dev.get(), bw);
    if (r != HACKRF_SUCCESS) {
        error = hackRfError("hackrf_set_baseband_filter_bandwidth", r);
        return false;
    }
    r = hackrf_set_freq(m_dev.get(), config.frequencyHz);
    if (r != HACKRF_SUCCESS) {
        error = hackRfError("hackrf_set_freq", r);
        return false;
    }
    hackrf_set_antenna_enable(m_dev.get(), 0); // never power the antenna port
    r = hackrf_set_amp_enable(m_dev.get(), config.amp ? 1 : 0);
    if (r != HACKRF_SUCCESS) {
        error = hackRfError("hackrf_set_amp_enable", r);
        return false;
    }
    r = hackrf_set_txvga_gain(m_dev.get(), uint32_t(config.gainDb));
    if (r != HACKRF_SUCCESS) {
        error = hackRfError("hackrf_set_txvga_gain", r);
        return false;
    }
    return true;
}

void HackRfSink::setGain(double db)
{
    if (m_dev)
        hackrf_set_txvga_gain(m_dev.get(), uint32_t(db));
}

void HackRfSink::setAmp(bool on)
{
    if (m_dev)
        hackrf_set_amp_enable(m_dev.get(), on ? 1 : 0);
}

struct HackRfCallbacks {
    static int tx(hackrf_transfer* t);
};

int HackRfCallbacks::tx(hackrf_transfer* t)
{
    auto* self = static_cast<HackRfSink*>(t->tx_ctx);
    int8_t* buf = reinterpret_cast<int8_t*>(t->buffer);
    // Always fill the whole USB buffer (older libhackrf versions ignore
    // valid_length for TX, newer ones send valid_length bytes).
    const size_t want = size_t(t->buffer_length);
    t->valid_length = t->buffer_length;
    size_t got = self->m_ring ? self->m_ring->read(buf, want) : 0;
    if (got < want) {
        std::memset(buf + got, 0, want - got);
        self->m_underruns++;
    }
    return 0;
}

bool HackRfSink::startTx(IqRing* ring, std::string& error)
{
    if (!m_dev) {
        error = "HackRF not open";
        return false;
    }
    m_ring = ring;
    m_underruns = 0;
    const int r = hackrf_start_tx(m_dev.get(), &HackRfCallbacks::tx, this);
    if (r != HACKRF_SUCCESS) {
        error = hackRfError("hackrf_start_tx", r);
        return false;
    }
    m_tx = true;
    return true;
}

void HackRfSink::stopTx()
{
    if (m_dev && m_tx) {
        hackrf_stop_tx(m_dev.get());
        m_tx = false;
    }
    m_ring = nullptr;
}

bool HackRfSink::streaming() const
{
    return m_dev && m_tx && hackrf_is_streaming(m_dev.get()) == HACKRF_TRUE;
}

} // namespace sdr4atv
