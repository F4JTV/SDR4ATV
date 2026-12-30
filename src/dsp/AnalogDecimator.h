// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <complex>
#include <cstddef>
#include <vector>

namespace sdr4atv {

// Analogue television (vestigial sideband, vision carrier at 0 Hz) from
// 16 to 10 Msps, for the radios behind a slow link. The signal reaches from
// 1.25 MHz below to 6.6 MHz above the vision carrier: it is first centred on
// 0 Hz, then it fits in 10 Msps with every sound carrier.
class AnalogDecimator
{
public:
    static constexpr double kInputRate = 16e6;
    static constexpr double kOutputRate = 10e6;
    // Middle of the signal, relative to the vision carrier (a multiple of
    // 16 MHz / 2048, for a periodic oscillator)
    static constexpr int kShiftSteps = 349;
    static constexpr double kShiftHz = kInputRate / 2048 * kShiftSteps; // 2.727 MHz

    // inverted: sound below the vision carrier (system L')
    explicit AnalogDecimator(bool inverted);
    // Appends about n * 5 / 8 samples to out.
    void process(const std::complex<float>* in, size_t n, std::vector<std::complex<float>>& out);

private:
    static constexpr int kUp = 5, kDown = 8, kTaps = 48; // taps per phase
    std::vector<std::complex<float>> m_oscillator;
    size_t m_step = 0;                       // position in m_oscillator
    std::vector<float> m_phase[kUp];         // each tap twice (I and Q), oldest sample first
    std::vector<std::complex<float>> m_buf;  // history + current block
    size_t m_position = 0;                   // next output, in 1/80 us from the start of the new samples
};

} // namespace sdr4atv
