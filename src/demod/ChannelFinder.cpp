// SPDX-License-Identifier: GPL-3.0-or-later
#include "ChannelFinder.h"
#include "Demodulator.h"

#include "dect2/dsp/fftutil.h"

#include <algorithm>
#include <cmath>

namespace sdr4atv {

struct ChannelFinder::Fft {
    explicit Fft(int n) : fft(n), window(size_t(n)), work(size_t(n))
    {
        for (int i = 0; i < n; i++)
            window[size_t(i)] = float(0.5 - 0.5 * std::cos(2.0 * M_PI * i / n));
    }
    dect2::Fft fft;
    std::vector<float> window;
    std::vector<std::complex<float>> work;
};

ChannelFinder::ChannelFinder() = default;
ChannelFinder::~ChannelFinder() = default;

void ChannelFinder::configure(double sampleRate, std::vector<double> widths)
{
    m_rate = sampleRate;
    m_widths = std::move(widths);
    double narrowest = 1e12;
    for (double w : m_widths)
        narrowest = std::min(narrowest, w);
    // 150 points across the narrowest channel, within reason
    m_size = 1024;
    while (m_size < 65536 && sampleRate / m_size > narrowest / 150.0)
        m_size *= 2;
    m_fft = std::make_unique<Fft>(m_size);
    m_wanted = 48;
    // a part of the samples is enough where there are many
    m_stride = std::max(size_t(m_size) / 2, size_t(sampleRate * 0.1 / m_wanted));
    reset();
}

void ChannelFinder::reset()
{
    m_power.assign(size_t(m_size), 0.0);
    m_part.clear();
    m_done = 0;
    m_skip = 0;
    m_channels.clear();
}

bool ChannelFinder::feed(const std::complex<float>* x, size_t n)
{
    bool fresh = false;
    while (n > 0) {
        const size_t skip = std::min(m_skip, n);
        m_skip -= skip;
        const size_t take = std::min(n - skip, size_t(m_size) - m_part.size());
        m_part.insert(m_part.end(), x + skip, x + skip + take);
        x += skip + take;
        n -= skip + take;
        if (m_part.size() < size_t(m_size))
            break;
        transform();
        if (m_stride < size_t(m_size)) {
            m_part.erase(m_part.begin(), m_part.begin() + long(m_stride));
        } else {
            m_part.clear();
            m_skip = m_stride - size_t(m_size);
        }
        if (++m_done >= m_wanted) {
            search();
            std::fill(m_power.begin(), m_power.end(), 0.0);
            m_done = 0;
            fresh = true;
        }
    }
    return fresh;
}

void ChannelFinder::transform()
{
    for (int i = 0; i < m_size; i++)
        m_fft->work[size_t(i)] = m_part[size_t(i)] * m_fft->window[size_t(i)];
    m_fft->fft.forward(m_fft->work.data());
    for (int i = 0; i < m_size; i++)
        m_power[size_t((i + m_size / 2) % m_size)] += std::norm(m_fft->work[size_t(i)]);
}

void ChannelFinder::search()
{
    // the peak that many radios have at the centre
    const int mid = m_size / 2;
    const double beside = 0.5 * (m_power[size_t(mid - 4)] + m_power[size_t(mid + 4)]);
    for (int i = mid - 3; i <= mid + 3; i++)
        m_power[size_t(i)] = std::min(m_power[size_t(i)], beside);
    m_sum.assign(size_t(m_size) + 1, 0.0);
    for (int i = 0; i < m_size; i++)
        m_sum[size_t(i) + 1] = m_sum[size_t(i)] + m_power[size_t(i)];
    const double bin = m_rate / m_size;
    // rounding errors, when a radio sends the same value again and again
    if (m_sum.back() < 1e-9 * m_wanted * double(m_size) * m_size)
        return m_channels.clear();
    // mean power from bin a to bin b; -1 outside the spectrum
    const auto mean = [&](double a, double b) {
        const int from = std::max(0, int(std::lround(a))), to = std::min(m_size, int(std::lround(b)));
        return to - from < 2 ? -1.0 : (m_sum[size_t(to)] - m_sum[size_t(from)]) / (to - from);
    };

    struct Found {
        Channel channel;
        double score;
    };
    std::vector<Found> found;
    for (double width : m_widths) {
        const double w = terrestrialOccupied(width) / bin;
        const double strip = std::max(3.0, w * 0.04), gap = std::max(1.5, w * 0.008);
        if (w < 24 || w + 2 * gap > m_size)
            continue;
        double best = 0.0;
        int bestAt = -1;
        const auto keep = [&] {
            if (bestAt < 0)
                return;
            // the centre from the points where the power falls to half
            const double in = mean(bestAt + w * 0.05, bestAt + w * 0.95);
            const auto edge = [&](double around, int step) {
                const double out = std::max(0.0, mean(around - (step > 0 ? gap + strip : -gap), around + (step > 0 ? -gap : gap + strip)));
                const double half = 0.5 * (in + out);
                double at = around - step * (gap + 2);
                for (int k = 0; k < int(2 * gap) + 5; k++, at += step) {
                    const double p = mean(at - 1, at + 1);
                    if (p >= half)
                        return at;
                }
                return around;
            };
            const double lo = edge(bestAt, 1), hi = edge(bestAt + w, -1);
            const double outLow = mean(bestAt - gap - strip, bestAt - gap), outHigh = mean(bestAt + w + gap, bestAt + w + gap + strip);
            const double noise = outLow < 0 ? outHigh : outHigh < 0 ? outLow : 0.5 * (outLow + outHigh);
            const double snr = noise > 0 ? 10.0 * std::log10(std::max(1e-3, in / noise - 1.0)) : 0.0;
            found.push_back({ { ((lo + hi) / 2.0 - mid) * bin, width, snr }, best });
            best = 0.0;
            bestAt = -1;
        };
        for (int at = 0; at + w <= m_size; at++) {
            const double inLow = mean(at + gap, at + gap + strip), inHigh = mean(at + w - gap - strip, at + w - gap);
            const double outLow = mean(at - gap - strip, at - gap), outHigh = mean(at + w + gap, at + w + gap + strip);
            if (outLow < 0 && outHigh < 0)
                continue;
            const double low = outLow > 0 ? inLow / outLow : 1e9, high = outHigh > 0 ? inHigh / outHigh : 1e9;
            const double score = std::min(low, high);
            if (score > 1.7) { // 2.3 dB
                // flat inside: one signal, not two side by side
                const double least = 0.5 * std::max(outLow, outHigh) + 0.12 * (inLow + inHigh);
                int holes = 0;
                for (int k = 0; k < 16; k++)
                    holes += mean(at + w * k / 16, at + w * (k + 1) / 16) < least;
                if (holes <= 3 && score > best) {
                    best = score;
                    bestAt = at;
                }
            }
            if (bestAt >= 0 && at - bestAt > w / 2)
                keep();
        }
        keep();
    }
    // one width for each place
    std::sort(found.begin(), found.end(), [](const Found& a, const Found& b) { return a.score > b.score; });
    m_channels.clear();
    for (const Found& f : found) {
        const bool taken = std::any_of(m_channels.begin(), m_channels.end(), [&](const Channel& c) {
            return std::fabs(c.centreHz - f.channel.centreHz) < (c.widthHz + f.channel.widthHz) * 0.45;
        });
        if (!taken)
            m_channels.push_back(f.channel);
    }
}

} // namespace sdr4atv
