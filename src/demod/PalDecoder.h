// SPDX-License-Identifier: GPL-3.0-or-later
//
// Decoder of a composite video signal: PAL, 625 lines, 25 pictures per second
// (ITU-R BT.1700), or the same in black and white. Finds the synchronisation
// and the levels by itself, whatever the polarity; reads the teletext and the
// widescreen signalling of the lines above the picture.
#pragma once

#include "AnalogueDsp.h"
#include "Demodulator.h"

#include <array>
#include <complex>
#include <cstdint>
#include <vector>

namespace sdr4atv {

class PalDecoder
{
public:
    static constexpr int kPixels = 768, kRows = 576;

    struct State {
        bool lines = false, fields = false, colour = false;
        bool negative = false;     // synchronisation at the top
        bool progressive = false;  // 312 lines, without interlacing
        bool wide = false;         // 16:9, from the signalling
        double lineRate = 0.0;     // Hz
        double noise = 1.0;        // rms, white = 1
        double syncLevel = 0.0;    // of the input: synchronisation, black, white
        double blackLevel = 0.0, whiteLevel = 0.0;
        uint64_t pictures = 0, textPackets = 0;
        std::vector<float> line;   // one line of the picture, white = 1
    };

    // bandHz: how far the picture reaches in this signal. syncToWhite: height of
    // the synchronisation, against that of white: 0.43 on a cable (0.3 V, 0.7 V)
    void configure(double sampleRate, double bandHz, double syncToWhite = 3.0 / 7.0);
    void reset();
    void setOutput(const AnalogueOutput* out) { m_out = out; }
    // time: of the first sample
    void feed(const float* x, size_t n, double time);
    const State& state() const { return m_state; }

private:
    static constexpr int kGrid = 945;   // points per line of 64 us: 768 in the picture
    static constexpr int kFirst = 153;  // of the picture
    static constexpr int kFieldRows = kRows / 2;
    static constexpr double kCycles = 283.7516; // of the subcarrier per line
    static constexpr double kPoint = 64.0 / kGrid;            // us
    static constexpr double kPointZero = 10.40 - 152.5 * kPoint; // us after the synchronisation

    // One line of a field, white = 1
    struct Row {
        std::array<float, kPixels> y;
        // the colour: V in x, -U in y; and the subcarrier, to take it out of y
        std::array<float, kPixels> cx, cy, wx, wy;
        float turn = 1.0f; // the V switch of PAL
        bool there = false, colour = false;
    };

    double us(double t) const { return t * 1e-6 * m_rate; } // microseconds in samples
    const float* sample(double position) const { return m_x.data() + (int64_t(position) - m_base); }
    double mean(double from, double to) const; // positions
    bool acquire();
    void line();
    bool edge(double& at) const;
    void levels();
    void vertical(bool firstHalf, float share);
    void points();
    void picture(int field, int row);
    void burst();
    void fieldDone(int field);
    void render(int field);
    void weave();
    void deliver();
    void teletext();
    void widescreen();
    void lose();

    const AnalogueOutput* m_out = nullptr;
    double m_rate = 0.0;  // samples per second
    double m_band = 5e6;
    double m_syncToWhite = 3.0 / 7.0;
    Interpolator m_line;  // input samples -> points of the line

    std::vector<float> m_x; // input; m_base = number of the first sample
    int64_t m_base = 0;
    double m_time0 = 0.0;   // time of sample 0

    // ---- lines
    bool m_locked = false;
    double m_pos = 0.0;    // leading edge of the synchronisation of the current line
    double m_period = 0.0; // samples per line
    double m_sign = 1.0;   // -1: synchronisation at the top
    double m_blank = 0.0, m_height = 0.0; // levels, m_sign applied; height = blank - synchronisation
    int m_seen = 0;        // lines since the lock
    double m_found = 0.0;  // share of the lines whose edge was found
    int64_t m_searchFrom = 0;
    bool m_otherSign = false; // the most likely polarity led to nothing

    // ---- fields
    std::array<float, 7> m_broad{}; // the last half lines: 1 = all synchronisation
    int m_number = 0;               // of the line, 1..625; 0 = not known
    int m_trust = 0;
    int m_since = 0;                // half lines since the last field
    int m_short = 0;                // fields of 312 or 313 lines in a row

    // ---- the current line, white = 1
    std::array<float, kGrid> m_y{};

    // ---- colour
    double m_cycles = kCycles;  // of the subcarrier per line
    double m_phase = 0.0;       // at point 0 of the line, cycles
    double m_tableCycles = 0.0;
    std::array<float, kGrid> m_tableX{}, m_tableY{}, m_mixX{}, m_mixY{};
    std::array<float, 13> m_low{}; // low-pass: half of it, the middle last
    std::complex<double> m_lastBurst{ 0, 0 }, m_lastPair{ 0, 0 }, m_turn{ 0, 0 }, m_axis{ 0, 0 };
    double m_turnPower = 0.0;
    double m_burstSize = 0.0, m_switch = 0.0;
    int64_t m_burstLine = -10, m_pairLine = -10; // where they come from
    int64_t m_count = 0;        // of lines
    int m_pairs = 0;            // while the subcarrier is looked for
    bool m_tracking = false;

    // ---- pictures
    std::vector<Row> m_rows;    // of one field
    std::vector<float> m_combX, m_combY;
    std::vector<uint32_t> m_rgb;
    std::vector<uint8_t> m_luma, m_before; // of this picture and of the one before
    bool m_there[2] = { false, false };
    int m_fieldCount = 0;
    double m_start = 0.0;       // time of the picture
    int m_wideVotes = 0;
    double m_variance = 1.0;
    State m_state;
};

} // namespace sdr4atv
