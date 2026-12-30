// SPDX-License-Identifier: GPL-3.0-or-later
//
// Small tools of the analogue receiver.
#pragma once

#include <cmath>
#include <complex>
#include <cstddef>
#include <vector>

namespace sdr4atv {

constexpr double kTau = 6.283185307179586;

// Sum of products, in eight parts: the compiler makes vectors of it
inline float dot(const float* a, const float* b, size_t n)
{
    float s[8] = {};
    size_t i = 0;
    for (; i + 8 <= n; i += 8)
        for (size_t k = 0; k < 8; k++)
            s[k] += a[i + k] * b[i + k];
    float r = (s[0] + s[4]) + (s[1] + s[5]) + ((s[2] + s[6]) + (s[3] + s[7]));
    for (; i < n; i++)
        r += a[i] * b[i];
    return r;
}

// Angle of (x, y), to 2e-4 rad; no branches
inline float fastAngle(float y, float x)
{
    const float ax = std::fabs(x), ay = std::fabs(y);
    const float hi = ax > ay ? ax : ay, lo = ax > ay ? ay : ax;
    const float a = lo / (hi + 1e-30f), s = a * a;
    float r = ((-0.0464964749f * s + 0.15931422f) * s - 0.327622764f) * s * a + a;
    r = ay > ax ? 1.57079637f - r : r;
    r = x < 0.0f ? 3.14159274f - r : r;
    return y < 0.0f ? -r : r;
}

inline double sinc(double x) { return std::fabs(x) < 1e-9 ? 1.0 : std::sin(M_PI * x) / (M_PI * x); }

// Blackman window, x from -1 to 1
inline double window(double x)
{
    return std::fabs(x) >= 1.0 ? 0.0 : 0.42 + 0.5 * std::cos(M_PI * x) + 0.08 * std::cos(2.0 * M_PI * x);
}

// Values of a band-limited signal between its samples, limited to `cut` (-6 dB,
// in cycles per sample) at the same time
class Interpolator
{
public:
    static constexpr int kPhases = 256;

    void design(double cut, int taps)
    {
        m_taps = (taps + 7) & ~7;
        m_h.assign(size_t(m_taps) * (kPhases + 1), 0.0f);
        const double half = m_taps / 2.0;
        for (int p = 0; p <= kPhases; p++) {
            double sum = 0.0;
            std::vector<double> h(static_cast<size_t>(m_taps));
            for (int k = 0; k < m_taps; k++) {
                const double t = k - (half - 1.0) - double(p) / kPhases;
                h[size_t(k)] = 2.0 * cut * sinc(2.0 * cut * t) * window(t / half);
                sum += h[size_t(k)];
            }
            for (int k = 0; k < m_taps; k++)
                m_h[size_t(p * m_taps + k)] = float(h[size_t(k)] / sum);
        }
    }
    int reach() const { return m_taps / 2 + 1; } // samples needed on each side
    // At x[position]; x is valid from position - reach() to position + reach()
    float at(const float* x, double position) const
    {
        const double whole = std::floor(position);
        const int p = int((position - whole) * kPhases + 0.5);
        return dot(x + std::ptrdiff_t(whole) - (m_taps / 2 - 1), &m_h[size_t(p * m_taps)], size_t(m_taps));
    }

private:
    int m_taps = 8;
    std::vector<float> m_h;
};

} // namespace sdr4atv
