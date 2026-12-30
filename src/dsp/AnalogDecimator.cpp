// SPDX-License-Identifier: GPL-3.0-or-later
#include "AnalogDecimator.h"

#include <algorithm>
#include <cmath>

namespace sdr4atv {

namespace {
double besselI0(double x)
{
    double sum = 1.0, term = 1.0;
    for (int k = 1; k < 50; k++) {
        term *= (x / (2.0 * k)) * (x / (2.0 * k));
        sum += term;
        if (term < 1e-12 * sum)
            break;
    }
    return sum;
}
} // namespace

AnalogDecimator::AnalogDecimator(bool inverted)
{
    m_oscillator.resize(2048);
    for (int i = 0; i < 2048; i++) {
        const double a = 2.0 * M_PI * double((long(i) * kShiftSteps) % 2048) / 2048.0;
        m_oscillator[size_t(i)] = { float(std::cos(a)), float(inverted ? std::sin(a) : -std::sin(a)) };
    }
    // Low-pass filter at 80 Msps: flat up to 4.15 MHz, 80 dB down from
    // 5.85 MHz (what is above folds back outside the signal)
    const int n = kUp * kTaps;
    const double cutoff = 5e6 / (kInputRate * kUp), beta = 7.86;
    std::vector<double> h(static_cast<size_t>(n));
    double sum = 0.0;
    for (int i = 0; i < n; i++) {
        const double t = i - (n - 1) / 2.0;
        const double r = 2.0 * t / (n - 1);
        const double x = 2.0 * M_PI * cutoff * t;
        h[size_t(i)] = std::sin(x) / x * besselI0(beta * std::sqrt(std::max(0.0, 1.0 - r * r)));
        sum += h[size_t(i)];
    }
    for (int p = 0; p < kUp; p++) {
        m_phase[p].resize(2 * kTaps);
        for (int k = 0; k < kTaps; k++) {
            const float c = float(h[size_t(p + kUp * k)] * kUp / sum);
            m_phase[p][size_t(2 * (kTaps - 1 - k))] = c;
            m_phase[p][size_t(2 * (kTaps - 1 - k) + 1)] = c;
        }
    }
    m_buf.assign(kTaps - 1, { 0.0f, 0.0f });
}

void AnalogDecimator::process(const std::complex<float>* in, size_t n, std::vector<std::complex<float>>& out)
{
    const size_t history = kTaps - 1;
    m_buf.resize(history + n);
    for (size_t i = 0; i < n; i++) {
        const std::complex<float> o = m_oscillator[(m_step + i) & 2047], s = in[i];
        m_buf[history + i] = { s.real() * o.real() - s.imag() * o.imag(),
                               s.real() * o.imag() + s.imag() * o.real() };
    }
    m_step = (m_step + n) & 2047;

    const size_t end = n * kUp;
    out.reserve(out.size() + n * kUp / kDown + 1);
    for (; m_position < end; m_position += kDown) {
        // newest sample of the window: input m_position / 5
        const float* x = reinterpret_cast<const float*>(m_buf.data() + m_position / kUp);
        const float* c = m_phase[m_position % kUp].data();
        // eight sums side by side: every compiler turns them into vectors
        float a[8] = {};
        for (int k = 0; k < 2 * kTaps; k += 8)
            for (int j = 0; j < 8; j++)
                a[j] += c[k + j] * x[k + j];
        out.emplace_back(a[0] + a[2] + a[4] + a[6], a[1] + a[3] + a[5] + a[7]);
    }
    m_position -= end;
    std::copy(m_buf.end() - long(history), m_buf.end(), m_buf.begin());
    m_buf.resize(history);
}

} // namespace sdr4atv
