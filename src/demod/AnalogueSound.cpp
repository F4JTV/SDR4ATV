// SPDX-License-Identifier: GPL-3.0-or-later
#include "AnalogueSound.h"

#include <algorithm>

namespace sdr4atv {

namespace {
constexpr double kDeviation = 50e3; // full scale
constexpr double kPeriod = 0.1;     // s, of the measurement
constexpr double kEnough = 9.0;     // dB, to choose a carrier; 4 less to keep it
}

void AnalogueSound::configure(double sampleRate, const std::vector<double>& places, bool complexInput)
{
    m_rate = sampleRate;
    m_down = std::max(1, int(m_rate / 380e3));
    m_middle = m_rate / m_down;
    m_taps = (int(3.6 * m_rate / 200e3) + 7) & ~7; // stops 200 kHz beyond the pass band
    m_channels.clear();
    for (double hz : places) {
        if (!complexInput && hz + 100e3 > m_rate * 0.48)
            continue;
        Channel c;
        c.hz = hz;
        c.hx.resize(size_t(m_taps));
        c.hy.resize(size_t(m_taps));
        const double cut = 130e3 / m_rate, half = m_taps / 2.0;
        double sum = 0.0;
        for (int k = 0; k < m_taps; k++)
            sum += 2.0 * cut * sinc(2.0 * cut * (k - half + 0.5)) * window((k - half + 0.5) / half);
        for (int k = 0; k < m_taps; k++) {
            const double h = 2.0 * cut * sinc(2.0 * cut * (k - half + 0.5)) * window((k - half + 0.5) / half) / sum;
            // e^(-jwk): from the carrier to zero; the start of each output is
            // turned on by `step`
            const double a = -kTau * hz / m_rate * k;
            c.hx[size_t(k)] = float(h * std::cos(a));
            c.hy[size_t(k)] = float(h * std::sin(a));
        }
        const double s = -kTau * std::remainder(hz / m_rate * m_down, 1.0);
        c.step = { float(std::cos(s)), float(std::sin(s)) };
        c.turn = { 1.0f, 0.0f };
        m_channels.push_back(std::move(c));
    }
    m_low.design(15e3 / m_middle, std::clamp(int(m_middle / 48e3 * 14.0), 16, 256));
    m_deemphasis = float(1.0 - std::exp(-1.0 / (50e-6 * m_middle)));
    reset();
}

void AnalogueSound::reset()
{
    m_chosen = -1;
    m_measured = m_away = 0.0;
    m_x.clear();
    m_y.clear();
    m_next = 0;
    m_audio.assign(size_t(m_low.reach()) * 2, 0.0f);
    m_at = m_low.reach();
    m_emphasis = 0.0f;
    m_dc = 0.0;
    m_volume = 0.0f;
    for (Channel& c : m_channels)
        c.m2 = c.m4 = c.quality = 0.0;
}

void AnalogueSound::feed(const float* x, size_t n, double time) { run(x, nullptr, n, time); }
void AnalogueSound::feed(const float* re, const float* im, size_t n, double time) { run(re, im, n, time); }

void AnalogueSound::run(const float* re, const float* im, size_t n, double time)
{
    if (m_channels.empty() || n == 0)
        return;
    const double t0 = time - double(m_x.size()) / m_rate; // of m_x[0]
    m_x.insert(m_x.end(), re, re + n);
    if (im)
        m_y.insert(m_y.end(), im, im + n);
    const size_t taps = size_t(m_taps);
    const size_t outputs = m_x.size() >= m_next + taps ? (m_x.size() - m_next - taps) / size_t(m_down) + 1 : 0;
    static thread_local std::vector<std::complex<float>> z;
    for (size_t c = 0; c < m_channels.size(); c++) {
        Channel& ch = m_channels[c];
        if (m_chosen >= 0 && int(c) != m_chosen)
            continue;
        z.resize(outputs);
        std::complex<float> turn = ch.turn;
        for (size_t k = 0; k < outputs; k++) {
            const float* x = &m_x[m_next + k * size_t(m_down)];
            float a = dot(x, ch.hx.data(), taps), b = dot(x, ch.hy.data(), taps);
            if (im) {
                const float* y = &m_y[m_next + k * size_t(m_down)];
                a -= dot(y, ch.hy.data(), taps);
                b += dot(y, ch.hx.data(), taps);
            }
            z[k] = std::complex<float>(a * turn.real() - b * turn.imag(), a * turn.imag() + b * turn.real());
            turn = std::complex<float>(turn.real() * ch.step.real() - turn.imag() * ch.step.imag(),
                                       turn.real() * ch.step.imag() + turn.imag() * ch.step.real());
            const double p = std::norm(z[k]);
            ch.m2 += p;
            ch.m4 += p * p;
        }
        ch.turn = turn / std::max(1e-6f, std::abs(turn));
        if (int(c) == m_chosen)
            play(z.data(), outputs, t0 + (double(m_next) + m_taps / 2.0) / m_rate);
    }
    m_next += outputs * size_t(m_down);
    if (m_next > 65536 || m_next > m_x.size() / 2) {
        const size_t cut = std::min(m_next, m_x.size());
        m_x.erase(m_x.begin(), m_x.begin() + std::ptrdiff_t(cut));
        if (im)
            m_y.erase(m_y.begin(), m_y.begin() + std::ptrdiff_t(cut));
        m_next -= cut;
    }

    // An FM carrier has a constant amplitude, noise and pictures do not: the
    // moments tell how much there is of each
    m_measured += double(n) / m_rate;
    if (m_measured < kPeriod)
        return;
    const double count = m_measured * m_middle;
    m_measured = 0.0;
    int best = -1;
    for (size_t c = 0; c < m_channels.size(); c++) {
        Channel& ch = m_channels[c];
        const double m2 = ch.m2 / count, m4 = ch.m4 / count, s = std::sqrt(std::max(0.0, 2.0 * m2 * m2 - m4));
        ch.quality = m2 > 0.0 ? 10.0 * std::log10(std::max(1e-3, s / std::max(1e-3 * m2, m2 - s))) : -30.0;
        ch.m2 = ch.m4 = 0.0;
        if (ch.quality > kEnough && (best < 0 || ch.quality > m_channels[size_t(best)].quality))
            best = int(c);
    }
    if (m_chosen < 0) {
        m_chosen = best;
        m_away = 0.0;
    } else if (m_channels[size_t(m_chosen)].quality > kEnough - 4.0) {
        m_away = 0.0;
    } else if ((m_away += kPeriod) > 1.0) {
        m_chosen = -1;
    }
}

void AnalogueSound::play(const std::complex<float>* z, size_t n, double time)
{
    if (n == 0)
        return;
    const float scale = float(m_middle / kTau / kDeviation);
    const bool wanted = m_away == 0.0;
    if (m_audio.empty())
        m_audioTime = time;
    m_audioTime = time - double(m_audio.size()) / m_middle;
    for (size_t k = 0; k < n; k++) {
        const std::complex<float> d = z[k] * std::conj(m_last);
        m_last = z[k];
        const float v = fastAngle(d.imag(), d.real()) * scale;
        m_dc += (v - m_dc) * 2e-5; // the carrier is not exactly where it should be
        m_volume += ((wanted ? 1.0f : 0.0f) - m_volume) * 1e-3f;
        m_emphasis += (std::clamp(v - float(m_dc), -2.0f, 2.0f) - m_emphasis) * m_deemphasis;
        m_audio.push_back(m_emphasis * m_volume);
    }
    const double step = m_middle / AnalogueOutput::kSoundRate;
    float out[1024];
    size_t have = 0;
    double first = m_audioTime + m_at / m_middle;
    const auto send = [&] {
        if (have && m_out && m_out->sound)
            m_out->sound(out, have, first, m_channels[size_t(m_chosen)].hz);
        have = 0;
        first = m_audioTime + m_at / m_middle;
    };
    while (m_at + m_low.reach() + 1 < double(m_audio.size())) {
        out[have++] = std::clamp(0.7f * m_low.at(m_audio.data(), m_at), -1.0f, 1.0f);
        m_at += step;
        if (have == 1024)
            send();
    }
    send();
    const size_t cut = size_t(std::max(0.0, m_at - m_low.reach() - 1));
    if (cut > 4096) {
        m_audio.erase(m_audio.begin(), m_audio.begin() + std::ptrdiff_t(cut));
        m_at -= double(cut);
    }
}

} // namespace sdr4atv
