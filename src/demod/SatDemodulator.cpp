// SPDX-License-Identifier: GPL-3.0-or-later
//
// DVB-S and DVB-S2 reception with the receiver of OnAir
// (src/third_party/onair).
#include "Demodulator.h"

#include "dect2/dvbs/dvbs_rx.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace sdr4atv {

namespace {

// Es/N0 (dB) from which a modulation is received without errors: DVB-S2, EN
// 302 307-1 table 13; DVB-S, the values used by the receivers of the amateurs
// (MiniTioune, Ryde).
double threshold(int standard, int modulation, const std::string& rate)
{
    struct Row {
        const char* rate;
        double qpsk, psk8, apsk16, apsk32;
    };
    static const Row s2[] = {
        { "1/4", -2.35, 99, 99, 99 },   { "1/3", -1.24, 99, 99, 99 },      { "2/5", -0.30, 99, 99, 99 },
        { "1/2", 1.00, 99, 99, 99 },    { "3/5", 2.23, 5.50, 99, 99 },     { "2/3", 3.10, 6.62, 8.97, 99 },
        { "3/4", 4.03, 7.91, 10.21, 12.73 }, { "4/5", 4.68, 99, 11.03, 13.64 }, { "5/6", 5.18, 9.35, 11.61, 14.28 },
        { "8/9", 6.20, 10.69, 12.89, 15.69 }, { "9/10", 6.42, 10.98, 13.13, 16.05 },
    };
    static const std::pair<const char*, double> s1[] = { { "1/2", 1.7 }, { "2/3", 3.3 }, { "3/4", 4.2 },
                                                         { "5/6", 5.1 }, { "6/7", 5.5 }, { "7/8", 5.8 } };
    if (standard == 1) {
        for (const auto& r : s1)
            if (rate == r.first)
                return r.second;
    } else if (standard == 2) {
        for (const Row& r : s2)
            if (rate == r.rate)
                return modulation == 0 ? r.qpsk : modulation == 1 ? r.psk8 : modulation == 2 ? r.apsk16
                                                                          : modulation == 3 ? r.apsk32 : 99;
    }
    return 99;
}

class SatDemodulator final : public Demodulator
{
public:
    void configure(double sampleRate, const DemodConfig& c) override
    {
        m_rx.configure(sampleRate);
        m_rx.setStandardHint(c.mode == RxMode::DvbS ? 1 : c.mode == RxMode::DvbS2 ? 2 : 0);
        m_rx.setSymbolRate(c.symbolRate);
        m_rx.setRollOff(c.rollOff);
        m_rx.setPlScrambling(c.plScrambling);
        m_rx.setIsi(c.streamId);
        m_rx.setComputeMode(0);
    }
    void setPackets(Packets handler) override
    {
        m_rx.setPacketCallback([handler = std::move(handler)](const uint8_t* p, size_t n, double) { handler(p, n); });
    }
    void select(double offsetHz) override { m_rx.selectCarrier(true, offsetHz); }
    void reset() override { m_rx.reset(); }
    void feed(const std::complex<float>* x, size_t n) override { m_rx.feed(x, n); }
    void setBlocking(bool on) override { m_rx.setBlocking(on); }

    bool stats(DemodStats& s) override
    {
        dect2::DvbsTelemetry t;
        if (!m_rx.telemetry(t, m_seq))
            return false;
        m_seq = t.seq;
        s = {};
        s.carrier = t.lockSpectrum;
        s.timing = t.lockTiming;
        s.phase = t.lockCarrier;
        s.frame = t.lockFrame;
        s.fec = t.lockFec;
        s.stream = t.tsLock;
        const bool known = t.lockFrame && t.standard > 0;
        s.standard = t.standard == 1 ? "DVB-S" : t.standard == 2 ? "DVB-S2" : t.standard == 3 ? "DVB-S2X" : "";
        if (known) {
            s.modulation = t.modulationName + " " + t.codeRate;
            char text[96];
            std::snprintf(text, sizeof(text), "%s%sroll-off %.2f%s",
                          t.standard < 2 ? "" : t.frameSize == 2 ? "short frames, " : t.frameSize == 1 ? "normal frames, " : "",
                          t.standard >= 2 && t.pilots ? "pilots, " : "", double(t.rollOff),
                          t.inverted ? ", inverted spectrum" : "");
            s.details = text;
            const double limit = threshold(t.standard, t.modulation, t.codeRate);
            s.marginKnown = limit < 50 && t.snrDb > -5;
            s.marginDb = t.snrDb - limit;
        }
        s.note = t.signalNote.find("(GSE)") != std::string::npos ? "This signal carries data (GSE), not television" : t.signalNote;
        s.symbolRate = t.symbolRate;
        s.occupiedHz = t.symbolRate * (1.0 + (t.rollOff > 0.01f ? double(t.rollOff) : 0.35));
        s.offsetHz = t.cfoHz;
        s.merDb = t.lockCarrier ? double(t.snrDb) : 0.0;
        s.ber = t.preFecBer;
        s.bitrate = t.tsLock ? t.netBitrate : 0.0;
        s.blocksGood = t.blocksOk;
        s.blocksBad = t.blocksBad;
        s.cuts = t.cuts;
        s.secondsLocked = t.tsLock ? t.secsSinceLock : 0.0;
        if (t.lockTiming)
            s.points = std::move(t.cells);
        for (const auto& c : t.carriers)
            s.carriers.push_back({ c.centerHz, c.rateHz, c.snrDb, c.selected });
        return true;
    }

private:
    dect2::DvbsReceiver m_rx;
    uint64_t m_seq = 0;
};

} // namespace

std::unique_ptr<Demodulator> createSatDemodulator() { return std::make_unique<SatDemodulator>(); }

} // namespace sdr4atv
