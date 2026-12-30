// SPDX-License-Identifier: GPL-3.0-or-later
//
// DVB-T and DVB-T2 reception with the receivers of OnAir
// (src/third_party/onair). They take samples at the rate of the modulation,
// with the channel at the centre: this finds it, brings it there, and starts
// again when it is lost.
#include "ChannelFinder.h"
#include "Demodulator.h"

#include "dect2/channels/chan_locate.h"
#include "dect2/dsp/exact_resampler.h"
#include "dect2/dvbt/dvbt.h"
#include "dect2/dvbt/dvbt_rx.h"
#include "dect2/tv/bbunpack.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <mutex>

namespace sdr4atv {

namespace {

// Signal to noise ratio (dB) from which a mode is received without errors:
// DVB-T, EN 300 744 table A.1; DVB-T2, TS 102 831 table 44
double threshold(bool t2, int modulation, int rate)
{
    static const double t[3][5] = { { 3.1, 4.9, 5.9, 6.9, 7.7 }, { 8.8, 11.1, 12.5, 13.5, 13.9 }, { 14.4, 16.5, 18.0, 19.3, 20.1 } };
    static const double t2s[4][6] = { { 1.0, 2.3, 3.1, 4.1, 4.7, 5.2 },
                                      { 6.0, 7.6, 8.9, 10.0, 10.8, 11.4 },
                                      { 9.9, 12.0, 13.5, 15.1, 16.1, 16.8 },
                                      { 13.2, 16.1, 17.8, 20.0, 21.3, 22.0 } };
    if (t2)
        return modulation >= 0 && modulation < 4 && rate >= 0 && rate < 6 ? t2s[modulation][rate] : 99;
    return modulation >= 0 && modulation < 3 && rate >= 0 && rate < 5 ? t[modulation][rate] : 99;
}

const char* const kModulations[] = { "QPSK", "16-QAM", "64-QAM", "256-QAM" };

class TerrestrialDemodulator final : public Demodulator
{
public:
    void configure(double sampleRate, const DemodConfig& c) override
    {
        m_rate = sampleRate;
        m_width = c.widthHz;
        // the widths of amateur television, then those of broadcasting
        std::vector<double> widths;
        if (m_width > 0.0)
            widths = { m_width };
        else
            for (double w : { 125e3, 150e3, 250e3, 333e3, 500e3, 1e6, 1.7e6, 2e6, 3e6, 4e6, 5e6, 6e6, 7e6, 8e6 })
                if (terrestrialOccupied(w) < sampleRate * 0.97)
                    widths.push_back(w);
        m_finder.configure(sampleRate, widths);
        reset();
    }
    void setPackets(Packets handler) override { m_packets = std::move(handler); }
    void select(double offsetHz) override
    {
        m_wantedHz = offsetHz;
        reset();
    }
    void reset() override
    {
        m_t.reset();
        m_t2.reset();
        m_running = 0.0;
        m_candidate = {};
        m_finder.reset();
        m_fresh = true;
        m_seen = 0;
        m_waited = m_dry = 0.0;
        m_received = false;
        m_inverted = false;
        m_told = {};
        std::lock_guard<std::mutex> lk(m_mutex);
        m_countPackets = m_countBits = 0;
        m_countSeconds = m_bitrate = 0.0;
        m_locked = 0.0;
    }
    void setBlocking(bool on) override { m_blocking = on; }

    void feed(const std::complex<float>* x, size_t n) override
    {
        const double seconds = double(n) / m_rate;
        m_waited += seconds;
        if (m_finder.feed(x, n)) {
            m_fresh = true;
            choose();
        }
        if (m_running <= 0.0)
            return;
        // the peak that many radios have at 0 Hz, before the mixer moves it. Slow
        // enough to leave a pilot that is a few hertz away.
        std::complex<float> sum = 0.0f;
        for (size_t i = 0; i < n; i++)
            sum += x[i];
        m_dc += (sum / float(n) - m_dc) * float(std::min(1.0, seconds / 0.05));
        m_work.resize(n);
        for (size_t i = 0; i < n; i++)
            m_work[i] = x[i] - m_dc;
        m_mixer.apply(m_work.data(), n);
        if (m_inverted)
            for (auto& v : m_work)
                v = std::conj(v);
        m_narrow.clear();
        m_resampler.process(m_work.data(), n, m_narrow);
        if (m_narrow.empty())
            return;
        if (m_t)
            m_t->feed(m_narrow.data(), m_narrow.size());
        else
            m_t2->feed(m_narrow.data(), m_narrow.size());
        const uint64_t packets = m_total;
        m_dry = packets != m_before ? 0.0 : m_dry + seconds;
        m_received = m_received || packets != m_before;
        m_before = packets;
    }

    bool stats(DemodStats& s) override;

private:
    void choose();
    void begin(double centreHz, double widthHz);
    void deliver(const uint8_t* p, size_t n, double seconds);
    void plpFrame(const dect2::PlpResult& r);

    ChannelFinder m_finder;
    ChannelFinder::Channel m_candidate{}; // of the last search
    dect2::ChannelMixer m_mixer;
    dect2::ExactResampler m_resampler;
    std::vector<std::complex<float>> m_work, m_narrow;
    // one of them, for the width in use. Their threads deliver packets.
    std::unique_ptr<dect2::DvbtReceiver> m_t;
    std::unique_ptr<dect2::T2Receiver> m_t2;
    Packets m_packets;

    double m_rate = 0.0, m_width = 0.0, m_wantedHz = 0.0;
    bool m_blocking = false;
    std::complex<float> m_dc = 0.0f;
    double m_running = 0.0;  // width being received, 0 = none
    double m_centreHz = 0.0;
    double m_waited = 0.0;   // s since the receiver was started
    double m_dry = 0.0;      // s without a packet
    bool m_received = false; // some packets came
    bool m_inverted = false; // DVB-T2: the spectrum has to be turned around
    std::atomic<uint64_t> m_total{ 0 };
    uint64_t m_before = 0;
    bool m_fresh = false;
    uint64_t m_seen = 0;
    dect2::RxTelemetry m_told;

    // DVB-T2, on the thread of the receiver
    dect2::BbUnpacker m_unpack;
    std::vector<uint8_t> m_frame;
    int m_lastFrame = -1;

    std::mutex m_mutex;
    uint64_t m_countPackets = 0, m_countBits = 0;
    double m_countSeconds = 0.0, m_bitrate = 0.0, m_locked = 0.0;
};

// The channel to receive, among those of the spectrum
void TerrestrialDemodulator::choose()
{
    const ChannelFinder::Channel* best = nullptr;
    double distance = 1e12;
    for (const auto& c : m_finder.channels()) {
        const double d = std::fabs(c.centreHz - m_wantedHz);
        if (d < std::max(30e3, 0.4 * c.widthHz) && d < distance) {
            distance = d;
            best = &c;
        }
    }
    // seen twice at the same place: not a whim of the noise
    const bool confirmed = best && best->widthHz == m_candidate.widthHz &&
                           std::fabs(best->centreHz - m_candidate.centreHz) < 0.03 * best->widthHz;
    m_candidate = best ? *best : ChannelFinder::Channel{};
    if (!confirmed)
        best = nullptr;
    if (m_running > 0.0) {
        // another one shows up, and this one has given nothing: it was not real
        const bool silent = m_t ? m_told.state == 0 : !m_told.p1Count;
        if (best && !m_received && silent && m_waited > 0.4 &&
            (best->widthHz != m_running || std::fabs(best->centreHz - m_centreHz) > 0.04 * m_running)) {
            m_inverted = false;
            begin(best->centreHz, best->widthHz);
            return;
        }
        const bool deaf = m_t2 && silent; // no frame has started: usually found in 0.3 s
        // DVB-T: the parameters are known after one or two frames, which last
        // up to 4 s in the narrowest channels
        const double frame = m_t && m_told.state > 0 ? m_told.frameMs / 1000.0 : 0.0;
        if (m_dry < (m_received ? 2.0 : deaf ? 1.5 : 4.0 + 3.0 * frame))
            return;
        if (!best && m_candidate.widthHz > 0.0)
            return; // the next search confirms it
        // Nothing comes out: start again, elsewhere if the signal has moved
        m_inverted = deaf && !m_received && !m_inverted;
    }
    if (best)
        begin(best->centreHz, best->widthHz);
    else if (m_width > 0.0 && m_candidate.widthHz <= 0.0)
        begin(m_wantedHz, m_width); // too weak to be seen, not always to be received
    else if (m_running > 0.0)
        reset();
}

void TerrestrialDemodulator::begin(double centreHz, double widthHz)
{
    const double rate = terrestrialRate(widthHz);
    m_t.reset();
    m_t2.reset();
    m_told = {};
    m_seen = 0;
    m_running = widthHz;
    m_centreHz = centreHz;
    m_waited = m_dry = 0.0;
    m_received = false;
    m_mixer.set(centreHz, m_rate);
    m_resampler.configure(m_rate, rate, 20);
    if (std::fabs(widthHz - kT2Width) < 1e3) {
        m_unpack = {};
        m_unpack.setSink([this](const uint8_t* p) { m_frame.insert(m_frame.end(), p, p + 188); });
        m_lastFrame = -1;
        m_t2 = std::make_unique<dect2::T2Receiver>();
        m_t2->setComputeMode(0);
        m_t2->setBlocking(m_blocking);
        m_t2->setPlpCallback([this](const dect2::PlpResult& r) { plpFrame(r); });
        m_t2->configure(rate, 1.7);
    } else {
        m_t = std::make_unique<dect2::DvbtReceiver>();
        m_t->setComputeMode(0);
        m_t->setPipelined(true, m_blocking);
        m_t->setPacketCallback([this](const uint8_t* p, size_t n, double seconds) { deliver(p, n, seconds); });
        m_t->configure(rate, widthHz / 1e6);
    }
}

void TerrestrialDemodulator::deliver(const uint8_t* p, size_t n, double seconds)
{
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_countPackets += n;
        m_countSeconds += seconds;
        m_locked += seconds;
        if (m_countSeconds >= 1.0) {
            m_bitrate = double(m_countPackets) * 1504.0 / m_countSeconds;
            m_countPackets = 0;
            m_countSeconds = 0.0;
        }
    }
    if (n == 0)
        return;
    m_total += n;
    if (m_packets)
        m_packets(p, n);
}

void TerrestrialDemodulator::plpFrame(const dect2::PlpResult& r)
{
    if (r.commonPlp)
        return;
    m_frame.clear();
    const int count = r.numT2Frames > 0 ? r.numT2Frames : 256;
    if (m_lastFrame >= 0 && r.t2Frame != (m_lastFrame + std::max(1, r.frameInterval)) % count)
        m_unpack.lost();
    m_lastFrame = r.t2Frame;
    for (const auto& f : r.frames) {
        if (f.bits.empty())
            m_unpack.lost();
        else
            m_unpack.push(f.bits, f.header);
    }
    deliver(m_frame.data(), m_frame.size() / 188, r.frameSec);
}

bool TerrestrialDemodulator::stats(DemodStats& s)
{
    dect2::RxTelemetry t;
    if (m_t ? m_t->telemetry(t, m_seen) : m_t2 && m_t2->telemetry(t, m_seen)) {
        m_seen = t.seq;
        if (!t.plpConst.empty())
            t.eqData = std::move(t.plpConst); // DVB-T2: with the two halves of the rotated points together again
        else if (t.eqData.empty())
            t.eqData = std::move(m_told.eqData);
        m_told = std::move(t);
        m_fresh = true;
    }
    if (!m_fresh)
        return false;
    m_fresh = false;
    s = {};
    const double rate = m_running > 0.0 ? terrestrialRate(m_running) : 0.0;
    s.carrier = m_running > 0.0;
    s.widthHz = m_running;
    s.occupiedHz = m_running > 0.0 ? terrestrialOccupied(m_running) : 0.0;
    s.offsetHz = m_centreHz + (m_inverted ? -m_told.cfoHz : m_told.cfoHz);
    if (m_running > 0.0) {
        const bool t2 = m_t2 != nullptr;
        s.standard = t2 ? "DVB-T2" : "DVB-T";
        s.timing = t2 ? m_told.state == 2 : m_told.state >= 1;
        s.phase = s.timing && m_told.chValid;
        s.frame = t2 ? m_told.l1postOk : m_told.dvbt.tpsOk;
        s.fec = t2 ? m_told.blocksOk > 0 : m_told.dvbt.fecSync;
        s.stream = m_received && m_dry < 1.5;
        char text[128];
        const char* const guard = t2 ? dect2::guardName(m_told.giIdx) : dect2::dvbt::guardName(m_told.giIdx);
        if (s.frame) {
            const int modulation = t2 ? m_told.plpFec.mod : m_told.dvbt.mod, code = t2 ? m_told.plpFec.rate : m_told.dvbt.crHp;
            static const char* const t2Rates[] = { "1/2", "3/5", "2/3", "3/4", "4/5", "5/6", "1/3", "2/5" };
            const char* const codeText = t2 ? (code >= 0 && code < 8 ? t2Rates[code] : "") : dect2::dvbt::rateName(code);
            const bool known = modulation >= 0 && modulation < 4 && (!t2 || m_told.plpValid);
            if (known) {
                s.modulation = std::string(kModulations[modulation]) + " " + codeText;
                const double limit = threshold(t2, modulation, code);
                s.merDb = t2 && m_told.plpMerDb > 0 && m_told.plpMerDb < 60 ? m_told.plpMerDb : double(m_told.dataSnrDb);
                s.marginKnown = limit < 50 && m_told.dataValid && !(m_told.dvbt.hier && !t2);
                s.marginDb = s.merDb - limit;
            }
            if (t2)
                std::snprintf(text, sizeof(text), "%dK%s, guard interval %s, PP%d", m_told.fftN / 1024, m_told.extCarriers ? " extended" : "",
                              guard, m_told.dataPp + 1);
            else
                std::snprintf(text, sizeof(text), "%dK, guard interval %s, cell ID %04X", m_told.fftN / 1024, guard, unsigned(m_told.dvbt.cellId));
            s.details = text;
        }
        if (t2 && !m_told.unsupported.empty())
            s.note = m_told.unsupported.front();
        if ((m_inverted || m_told.mirrored) && s.frame)
            s.details += ", inverted spectrum";
        s.blocksGood = m_told.blocksOk;
        s.blocksBad = m_told.blocksBad;
        if (s.timing)
            s.points = m_told.eqData;
        std::lock_guard<std::mutex> lk(m_mutex);
        s.bitrate = !s.stream ? 0.0 : t2 ? m_bitrate : dect2::dvbt::netBitrate({ m_told.dvbt.mode, m_told.dvbt.guard, m_told.dvbt.mod, m_told.dvbt.hier, m_told.dvbt.crHp }, rate);
        s.secondsLocked = s.stream ? m_locked : 0.0;
    }
    for (const auto& c : m_finder.channels())
        s.carriers.push_back({ c.centreHz, c.widthHz, c.snrDb, m_running > 0.0 && std::fabs(c.centreHz - m_centreHz) < 0.4 * c.widthHz });
    return true;
}

} // namespace

std::unique_ptr<Demodulator> createTerrestrialDemodulator() { return std::make_unique<TerrestrialDemodulator>(); }

} // namespace sdr4atv
