// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <complex>
#include <vector>

namespace sdr4atv {

// 2x interpolator using a linear-phase half-band FIR (Kaiser window).
// Odd output samples are computed by the polyphase branch, even samples
// are the delayed input (centre tap), so the cost is ~ntaps/4 MACs/sample.
class HalfbandInterpolator
{
public:
    explicit HalfbandInterpolator(int halfTaps = 16);
    // Appends 2*in.size() samples to out.
    void process(const std::complex<float>* in, size_t n,
                 std::vector<std::complex<float>>& out);

private:
    std::vector<float> m_branch;               // odd-phase coefficients
    std::vector<float> m_fold;                  // first half (branch is symmetric)
    std::vector<std::complex<float>> m_buf;     // history + current block
    int m_half;
};

// Interpolates by a power of two: half-band filters one after the other, the
// first one steep, the next ones, whose signal is ever narrower, short.
class InterpolatorChain
{
public:
    explicit InterpolatorChain(int factor);
    // Appends factor * n samples to out.
    void process(const std::complex<float>* in, size_t n, std::vector<std::complex<float>>& out);

private:
    std::vector<HalfbandInterpolator> m_stages;
    std::vector<std::complex<float>> m_tmp[2];
};

} // namespace sdr4atv
