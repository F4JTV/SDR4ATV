// SPDX-License-Identifier: GPL-3.0-or-later
//
// The sound of analogue television: a narrow FM carrier beside the picture
// (+-50 kHz, 50 us), found at one of the usual places.
#pragma once

#include "AnalogueDsp.h"
#include "Demodulator.h"

#include <memory>
#include <vector>

namespace sdr4atv {

class AnalogueSound
{
public:
    // places: frequencies to try, Hz. complexInput: samples of the radio, which
    // have to reach them; else a real signal, and those too high are left out.
    void configure(double sampleRate, const std::vector<double>& places, bool complexInput);
    void reset();
    void setOutput(const AnalogueOutput* out) { m_out = out; }
    // One of them; the samples have to follow each other. time: of the first one
    void feed(const float* x, size_t n, double time);
    void feed(const float* re, const float* im, size_t n, double time);

    double frequency() const { return m_chosen >= 0 ? m_channels[size_t(m_chosen)].hz : 0.0; } // 0 = no sound
    bool possible() const { return !m_channels.empty(); }

private:
    struct Channel {
        double hz = 0.0;
        std::vector<float> hx, hy;      // band-pass filter
        std::complex<float> step, turn; // to the middle of the channel, per output sample
        double m2 = 0.0, m4 = 0.0;      // moments of the amplitude
        double quality = 0.0;           // carrier to noise in the channel, dB
    };
    void run(const float* re, const float* im, size_t n, double time);
    void play(const std::complex<float>* z, size_t n, double time);

    const AnalogueOutput* m_out = nullptr;
    double m_rate = 0.0, m_middle = 0.0; // input, after the first filter
    int m_down = 1, m_taps = 0;
    std::vector<Channel> m_channels;
    int m_chosen = -1;
    double m_measured = 0.0, m_away = 0.0; // s
    std::vector<float> m_x, m_y;           // history and the block
    size_t m_next = 0;                     // first input sample of the next output

    // ---- the chosen one
    std::complex<float> m_last{ 1.0f, 0.0f };
    float m_emphasis = 0.0f, m_deemphasis = 0.0f; // state, coefficient
    double m_dc = 0.0;
    Interpolator m_low;                    // to 48 kHz
    std::vector<float> m_audio;
    double m_at = 0.0;                     // next output in m_audio
    double m_audioTime = 0.0;              // of m_audio[0]
    float m_volume = 0.0f;                 // fades in and out
};

} // namespace sdr4atv
