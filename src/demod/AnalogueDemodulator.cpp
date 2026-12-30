// SPDX-License-Identifier: GPL-3.0-or-later
//
// Analogue television of the amateurs:
//   FM-ATV: the composite picture, with the pre-emphasis of ITU-R F.405 and a
//     sound subcarrier, frequency-modulated;
//   AM-ATV: vestigial sideband, negative modulation, FM sound carrier (PAL B/G).
// One thread makes the composite signal and the sound, another one the
// pictures (PalDecoder). A radio too slow for the whole signal gives a picture
// all the same: less detail, and then neither colour nor sound.
#include "AnalogueSound.h"
#include "Demodulator.h"
#include "PalDecoder.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

namespace sdr4atv {

namespace {

constexpr double kRadioBand = 0.46; // of the sample rate, on each side of the centre
constexpr double kPi = 3.141592653589793;

using cfloat = std::complex<float>;

struct Block {
    std::vector<cfloat> iq;    // from the radio
    std::vector<float> video;  // to the decoder of the picture
    double time = 0.0;         // of the first sample
    bool restart = false;
};

// Blocks from one thread to another
class BlockQueue
{
public:
    void open()
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_closed = false;
        m_blocks.clear();
        m_size = 0;
    }
    void close()
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_closed = true;
        m_wake.notify_all();
    }
    // false: full, the block is dropped. wait: until there is room
    bool push(Block&& b, size_t size, size_t most, bool wait)
    {
        std::unique_lock<std::mutex> lk(m_mutex);
        if (wait)
            m_wake.wait(lk, [&] { return m_closed || m_size < most; });
        if (m_closed || m_size >= most)
            return false;
        m_size += size;
        m_blocks.emplace_back(std::move(b), size);
        m_wake.notify_all();
        return true;
    }
    bool pop(Block& b)
    {
        std::unique_lock<std::mutex> lk(m_mutex);
        m_wake.wait(lk, [&] { return m_closed || !m_blocks.empty(); });
        if (m_closed)
            return false;
        b = std::move(m_blocks.front().first);
        m_size -= m_blocks.front().second;
        m_blocks.pop_front();
        m_wake.notify_all();
        return true;
    }

private:
    std::mutex m_mutex;
    std::condition_variable m_wake;
    std::deque<std::pair<Block, size_t>> m_blocks;
    size_t m_size = 0;
    bool m_closed = true;
};

void fft(std::vector<std::complex<double>>& x)
{
    const size_t n = x.size();
    for (size_t i = 1, j = 0; i < n; i++) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap(x[i], x[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const std::complex<double> w = std::polar(1.0, -kTau / double(len));
        for (size_t i = 0; i < n; i += len) {
            std::complex<double> t = 1.0;
            for (size_t k = 0; k < len / 2; k++, t *= w) {
                const auto a = x[i + k], b = x[i + k + len / 2] * t;
                x[i + k] = a + b;
                x[i + k + len / 2] = a - b;
            }
        }
    }
}

// Real part of the complex filter h = hx + j hy; hx is symmetric, hy the
// opposite. Tap by tap over many samples: the compiler makes vectors of it.
// The result goes to every stride-th place of out
void flankFilter(const float* re, const float* im, const std::vector<float>& hx, const std::vector<float>& hy, float* out,
                 size_t n, size_t stride)
{
    const size_t taps = hx.size();
    for (size_t at = 0; at < n; at += 512) {
        const size_t count = std::min<size_t>(512, n - at);
        float sum[512] = {};
        for (size_t k = 0; k < taps / 2; k++) {
            const float a = hx[k], b = hy[k];
            const float *r0 = re + at + k, *r1 = re + at + taps - 1 - k, *i0 = im + at + k, *i1 = im + at + taps - 1 - k;
            for (size_t i = 0; i < count; i++)
                sum[i] += a * (r0[i] + r1[i]) - b * (i0[i] - i1[i]);
        }
        if (taps & 1)
            for (size_t i = 0; i < count; i++)
                sum[i] += hx[taps / 2] * re[at + taps / 2 + i];
        for (size_t i = 0; i < count; i++)
            out[(at + i) * stride] = sum[i];
    }
}

class AnalogueDemodulator final : public Demodulator
{
public:
    ~AnalogueDemodulator() override { stop(); }

    void configure(double sampleRate, const DemodConfig& c) override
    {
        stop();
        m_rate = sampleRate;
        m_config = c;
        prepare();
        m_in.open();
        m_baseband.open();
        m_front = std::thread(&AnalogueDemodulator::front, this);
        m_back = std::thread(&AnalogueDemodulator::back, this);
    }
    void setPackets(Packets) override {}
    void setAnalogueOutput(AnalogueOutput out) override { m_out = std::move(out); }
    void select(double offsetHz) override
    {
        if (offsetHz == m_offset)
            return;
        const DemodConfig c = m_config;
        m_offset = offsetHz;
        if (m_front.joinable())
            configure(m_rate, c); // the filters depend on it
    }
    void reset() override { m_restart = true; }
    void setBlocking(bool on) override { m_blocking = on; }

    void feed(const cfloat* x, size_t n) override
    {
        Block b;
        b.iq.assign(x, x + n);
        b.time = double(m_received.load()) / m_rate;
        b.restart = m_restart.exchange(false);
        m_received += n;
        if (!m_in.push(std::move(b), n, size_t(m_rate * (m_blocking ? 0.1 : 0.5)), m_blocking)) {
            m_restart = true;
            m_lost += n;
        }
    }

    bool stats(DemodStats& out) override
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        if (!m_fresh)
            return false;
        m_fresh = false;
        out = m_stats;
        return true;
    }

private:
    void stop()
    {
        m_in.close();
        m_baseband.close();
        if (m_front.joinable())
            m_front.join();
        if (m_back.joinable())
            m_back.join();
    }
    void prepare();
    void restart();
    void front();
    void back();
    void frequency(const cfloat* x, size_t n, std::vector<float>& video, double time);
    void amplitude(const cfloat* x, size_t n, std::vector<float>& video, double time);
    void findCarrier(const cfloat* x, size_t n);
    void report(const PalDecoder::State& s);

    DemodConfig m_config;
    AnalogueOutput m_out;
    double m_rate = 0.0, m_offset = 0.0;
    std::atomic<bool> m_restart{ false };
    bool m_blocking = false;
    std::atomic<uint64_t> m_received{ 0 };
    std::atomic<uint64_t> m_lost{ 0 };
    BlockQueue m_in, m_baseband;
    std::thread m_front, m_back;

    // ---- front
    double m_signal = 0.0; // Hz, from the centre of the samples, a mirrored spectrum turned back
    double m_top = 5e6;    // of the picture, Hz
    AnalogueSound m_sound;
    cfloat m_last{ 1.0f, 0.0f };
    float m_b0 = 1.0f, m_b1 = 0.0f, m_a1 = 0.0f, m_x1 = 0.0f, m_y1 = 0.0f; // de-emphasis
    double m_m2 = 0.0, m_m4 = 0.0, m_counted = 0.0;
    std::vector<float> m_angle, m_re, m_im; // one block; AM: with history
    std::vector<cfloat> m_turned;
    // AM: Nyquist flank; the second one gives the places half way between the
    // samples, where one real value per sample is not enough for the picture
    std::vector<float> m_hx, m_hy, m_gx, m_gy;
    double m_video = 0.0; // composite signal, values per second
    cfloat m_dc{ 0.0f, 0.0f };
    bool m_dcKnown = false;
    std::vector<cfloat> m_search;
    bool m_carrier = false;
    double m_phase = 0.0, m_step = 0.0; // of the vision carrier: rad, rad per sample
    double m_steady = 0.0;

    // ---- back
    PalDecoder m_pal;

    std::mutex m_mutex; // below
    double m_quality = 0.0;     // carrier to noise, dB
    double m_carrierHz = 0.0;   // AM
    double m_soundHz = 0.0;
    bool m_present = false, m_fresh = false;
    double m_locked = 0.0, m_lastTime = 0.0;
    DemodStats m_stats;
};

void AnalogueDemodulator::prepare()
{
    m_signal = m_config.mirrored ? -m_offset : m_offset;
    m_video = m_rate;
    m_gx.clear();
    m_gy.clear();
    const double above = m_rate * kRadioBand - m_signal, below = m_rate * kRadioBand + m_signal;
    std::vector<double> places;
    const double wanted = m_config.soundHz;
    if (wanted > 0.0)
        places = { wanted };
    else
        places = { 5.5e6, 6.0e6, 6.5e6 };
    if (m_config.am) {
        m_top = std::clamp(above, 0.3e6, 5.0e6);
        places.erase(std::remove_if(places.begin(), places.end(), [&](double hz) { return hz + 0.1e6 > above; }),
                     places.end());
        m_sound.configure(m_rate, places, true);
        // From nothing to everything around the vision carrier, where both
        // sidebands are transmitted: each frequency then counts once
        // The other end is sharp, for the sound: 0.4 MHz.
        const double flank = std::clamp(below, 0.15e6, 0.75e6), end = std::min(5.1e6, above);
        const int taps = (std::clamp(int(m_rate * 8e-6), 16, 160) + 7) & ~7;
        const int steps = 600;
        // Without room for all of it, a soft end: a sharp one doubles the outlines
        const double low = -flank, high = end, soft = end < 4.0e6 ? 0.45 * end : 0.0, df = (high - low) / steps;
        const auto design = [&](std::vector<float>& hx, std::vector<float>& hy, int size) {
            hx.assign(size_t(size), 0.0f);
            hy.assign(size_t(size), 0.0f);
            for (int k = 0; k < size; k++) {
                const double t = (k - size / 2.0 + 0.5);
                std::complex<double> h = 0.0;
                for (int i = 0; i < steps; i++) {
                    const double f = low + (i + 0.5) * df;
                    double g = f < flank ? (f + flank) / (2.0 * flank) : 1.0;
                    if (f > high - soft)
                        g *= 0.5 + 0.5 * std::cos(kPi * (f - high + soft) / soft);
                    h += std::polar(g * df / m_rate, kTau * f / m_rate * t);
                }
                h *= 0.54 + 0.46 * std::cos(2.0 * kPi * t / taps);
                // the oldest sample first: turned around
                hx[size_t(size - 1 - k)] = float(h.real() * 2.0);
                hy[size_t(size - 1 - k)] = float(h.imag() * 2.0);
            }
        };
        design(m_hx, m_hy, taps);
        if (m_top > 0.42 * m_rate) {
            m_video = 2.0 * m_rate;
            design(m_gx, m_gy, taps - 1); // its middle is half a sample earlier
        }
    } else {
        // the frequency deviation reaches further than the picture itself
        m_top = std::min(5.05e6, m_rate * 0.45);
        m_sound.configure(m_rate, places, false);
        const double c = 2.0 * m_rate, zero = kTau * 0.3130e6, pole = kTau * 1.5650e6;
        m_b0 = float((1.0 + c / pole) / (1.0 + c / zero));
        m_b1 = float((1.0 - c / pole) / (1.0 + c / zero));
        m_a1 = float((1.0 - c / zero) / (1.0 + c / zero));
    }
    m_sound.setOutput(&m_out);
    m_pal.configure(m_video, m_top, m_config.am ? 0.39 : 3.0 / 7.0); // BT.1701: 100, 75 and 11 %
    m_pal.setOutput(&m_out);
    restart();
    m_restart = false;
    std::lock_guard<std::mutex> lk(m_mutex);
    m_stats = {};
    m_fresh = true;
    m_present = false;
    m_locked = 0.0;
}

void AnalogueDemodulator::restart()
{
    m_sound.reset();
    m_x1 = m_y1 = 0.0f;
    m_m2 = m_m4 = m_counted = 0.0;
    m_re.clear();
    m_im.clear();
    m_search.clear();
    m_carrier = m_dcKnown = false;
    m_steady = 0.0;
}

void AnalogueDemodulator::front()
{
    Block b;
    double told = -1.0;
    while (m_in.pop(b)) {
        if (b.restart)
            restart();
        if (m_config.mirrored)
            for (cfloat& v : b.iq)
                v = std::conj(v);
        Block o;
        o.time = b.time;
        o.restart = b.restart;
        if (m_config.am)
            amplitude(b.iq.data(), b.iq.size(), o.video, b.time);
        else
            frequency(b.iq.data(), b.iq.size(), o.video, b.time);
        const double end = b.time + double(b.iq.size()) / m_rate;
        if (m_out.clock && (end - told > 0.02 || end < told)) {
            told = end;
            m_out.clock(end);
        }
        {
            std::lock_guard<std::mutex> lk(m_mutex);
            m_soundHz = m_sound.frequency();
        }
        const size_t n = o.video.size();
        if (m_config.am && !m_carrier) // nothing to show, which has to be told as well
            o.restart = true;
        if (n || o.restart)
            m_baseband.push(std::move(o), n, size_t(m_video * 0.3), true);
    }
}

void AnalogueDemodulator::frequency(const cfloat* x, size_t n, std::vector<float>& video, double time)
{
    if (n == 0)
        return;
    // The angle from sample to sample, around the middle of the signal
    m_angle.resize(n);
    m_turned.resize(n + 1);
    m_turned[0] = m_last;
    std::copy(x, x + n, m_turned.begin() + 1);
    m_last = x[n - 1];
    const float* s = reinterpret_cast<const float*>(m_turned.data());
    const double a = -kTau * m_signal / m_rate;
    const float c = float(std::cos(a)), d = float(std::sin(a));
    m_re.resize(n);
    m_im.resize(n);
    float* re = m_re.data();
    float* im = m_im.data();
    float* angle = m_angle.data();
    for (size_t i = 0; i < n; i++) {
        const float px = s[2 * i], py = s[2 * i + 1], qx = s[2 * i + 2], qy = s[2 * i + 3];
        const float u = qx * px + qy * py, v = qy * px - qx * py;
        re[i] = u * c - v * d;
        im[i] = u * d + v * c;
    }
    for (size_t i = 0; i < n; i++)
        angle[i] = fastAngle(im[i], re[i]);
    // The amplitude is constant, but for the noise
    float m2 = 0.0f, m4 = 0.0f;
    for (size_t i = 0; i < n; i += 3) {
        const float p = std::norm(x[i]);
        m2 += p;
        m4 += p * p;
    }
    m_m2 += m2;
    m_m4 += m4;
    m_counted += double((n + 2) / 3);
    if (m_counted * 3.0 > m_rate * 0.05) {
        const double q2 = m_m2 / m_counted, q4 = m_m4 / m_counted;
        const double carrier = std::sqrt(std::max(0.0, 2.0 * q2 * q2 - q4)), noise = std::max(1e-4 * q2, q2 - carrier);
        m_m2 = m_m4 = m_counted = 0.0;
        std::lock_guard<std::mutex> lk(m_mutex);
        m_quality = q2 > 0.0 ? 10.0 * std::log10(std::max(1e-3, carrier / noise)) : 0.0;
        m_present = m_quality > 2.0;
    }
    m_sound.feed(angle, n, time);
    video.resize(n);
    float x1 = m_x1, y1 = m_y1;
    for (size_t i = 0; i < n; i++) {
        const float y = m_b0 * angle[i] + m_b1 * x1 - m_a1 * y1;
        x1 = angle[i];
        y1 = y;
        video[i] = y;
    }
    m_x1 = x1;
    m_y1 = y1;
}

// The vision carrier is by far the strongest line of the spectrum
void AnalogueDemodulator::findCarrier(const cfloat* x, size_t n)
{
    constexpr size_t size = 32768;
    m_search.insert(m_search.end(), x, x + n);
    if (m_search.size() < 2 * size)
        return;
    std::vector<double> power(size, 0.0);
    std::vector<std::complex<double>> f(size);
    for (size_t part = 0; part < 3; part++) {
        for (size_t i = 0; i < size; i++)
            f[i] = std::complex<double>(m_search[part * size / 2 + i]) * (0.5 - 0.5 * std::cos(kTau * double(i) / size));
        fft(f);
        for (size_t i = 0; i < size; i++)
            power[i] += std::norm(f[i]);
    }
    m_search.clear();
    const auto bin = [&](long k) { return power[size_t((k % long(size) + long(size)) % long(size))]; };
    const double width = m_rate / size;
    const long middle = std::lround(m_signal / width), reach = std::lround(std::min(250e3, m_rate * 0.1) / width);
    long best = middle;
    for (long k = middle - reach; k <= middle + reach; k++)
        if (bin(k) > bin(best))
            best = k;
    // against what is around, one line frequency away and more
    double around = 0.0;
    int count = 0;
    for (long k = long(3e3 / width) + 3; k < long(12e3 / width) + 4; k++, count += 2)
        around += bin(best - k) + bin(best + k);
    const double ratio = bin(best) / std::max(1e-30, around / count);
    std::lock_guard<std::mutex> lk(m_mutex);
    m_present = ratio > 60.0;
    if (!m_present)
        return;
    const double a = std::sqrt(bin(best - 1)), b = std::sqrt(bin(best)), c = std::sqrt(bin(best + 1));
    const double fine = (c - a) / std::max(1e-30, a + b + c) * 1.3;
    m_step = kTau * (double(best) + fine) / size;
    m_phase = 0.0;
    m_carrier = true;
    m_steady = 0.5;
    m_carrierHz = m_step / kTau * m_rate;
}

void AnalogueDemodulator::amplitude(const cfloat* x, size_t n, std::vector<float>& video, double time)
{
    // The constant part of the samples comes from the radio: it is in the
    // middle of the picture
    m_turned.assign(x, x + n);
    cfloat* v = m_turned.data();
    cfloat sum = 0.0f;
    for (size_t i = 0; i < n; i++)
        sum += v[i];
    if (n) {
        const cfloat average = sum / float(n);
        m_dc = m_dcKnown ? m_dc + (average - m_dc) * float(std::min(1.0, double(n) / (m_rate * 0.1))) : average;
        m_dcKnown = true;
    }
    if (std::fabs(m_signal) > 50e3)
        for (size_t i = 0; i < n; i++)
            v[i] -= m_dc;
    if (!m_carrier) {
        findCarrier(v, n);
        m_re.clear();
        m_im.clear();
        return;
    }
    // Follows the phase of the carrier in steps of 8 us
    const size_t taps = m_hx.size(), old = m_re.size();
    const double t0 = time;
    m_re.resize(old + n);
    m_im.resize(old + n);
    float* re = &m_re[old];
    float* im = &m_im[old];
    const size_t step = std::max<size_t>(16, size_t(m_rate * 8e-6)) & ~size_t(7);
    for (size_t at = 0; at < n; at += step) {
        const size_t count = std::min(step, n - at);
        // eight oscillators side by side, so that the compiler makes vectors
        float ox[8], oy[8];
        const double cx = std::cos(m_step), cy = -std::sin(m_step);
        double wx = std::cos(m_phase), wy = -std::sin(m_phase);
        for (int k = 0; k < 8; k++) {
            ox[k] = float(wx);
            oy[k] = float(wy);
            const double t = wx * cx - wy * cy;
            wy = wx * cy + wy * cx;
            wx = t;
        }
        const float sx = float(wx * ox[0] + wy * oy[0]), sy = float(wy * ox[0] - wx * oy[0]);
        const float* in = reinterpret_cast<const float*>(v + at);
        float a = 0.0f, b = 0.0f;
        size_t i = 0;
        for (; i + 8 <= count; i += 8) {
            float px[8], py[8];
            for (int k = 0; k < 8; k++) {
                const float qx = in[2 * (i + size_t(k))], qy = in[2 * (i + size_t(k)) + 1];
                px[k] = qx * ox[k] - qy * oy[k];
                py[k] = qx * oy[k] + qy * ox[k];
                re[at + i + size_t(k)] = px[k];
                im[at + i + size_t(k)] = py[k];
                const float t = ox[k] * sx - oy[k] * sy;
                oy[k] = ox[k] * sy + oy[k] * sx;
                ox[k] = t;
            }
            for (int k = 0; k < 8; k++) {
                a += px[k];
                b += py[k];
            }
        }
        for (; i < count; i++) {
            const double p = m_phase + m_step * double(i);
            const cfloat q = v[at + i] * cfloat(float(std::cos(p)), float(-std::sin(p)));
            re[at + i] = q.real();
            im[at + i] = q.imag();
            a += q.real();
            b += q.imag();
        }
        const double size = std::sqrt(double(a) * a + double(b) * b) + 1e-20;
        m_steady += (a / size - m_steady) * 0.002;
        const double error = std::atan2(double(b), double(a));
        m_phase = std::remainder(m_phase + m_step * double(count) + 0.06 * error, kTau);
        m_step += 0.001 * error / double(count);
    }
    if (m_steady < 0.3) {
        m_carrier = false;
        std::lock_guard<std::mutex> lk(m_mutex);
        m_present = false;
        return;
    }
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_carrierHz = m_step / kTau * m_rate;
    }
    m_sound.feed(re, im, n, t0);
    if (m_re.size() >= taps) {
        const size_t outputs = m_re.size() - taps + 1;
        if (m_gx.empty()) {
            video.resize(outputs);
            flankFilter(m_re.data(), m_im.data(), m_hx, m_hy, video.data(), outputs, 1);
        } else {
            video.resize(2 * outputs);
            flankFilter(m_re.data(), m_im.data(), m_gx, m_gy, video.data(), outputs, 2);
            flankFilter(m_re.data(), m_im.data(), m_hx, m_hy, video.data() + 1, outputs, 2);
        }
        m_re.erase(m_re.begin(), m_re.begin() + std::ptrdiff_t(outputs));
        m_im.erase(m_im.begin(), m_im.begin() + std::ptrdiff_t(outputs));
    }
}

void AnalogueDemodulator::back()
{
    Block b;
    double told = 0.0;
    while (m_baseband.pop(b)) {
        if (b.restart)
            m_pal.reset();
        m_pal.feed(b.video.data(), b.video.size(), b.time);
        if (b.time - told > 0.1 || b.time < told) {
            report(m_pal.state());
            told = b.time;
        }
    }
}

void AnalogueDemodulator::report(const PalDecoder::State& s)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    DemodStats d;
    const double time = double(m_received.load()) / m_rate;
    d.carrier = m_present || s.lines;
    d.timing = s.lines;
    d.frame = s.fields;
    d.phase = s.colour;
    d.fec = m_soundHz > 0.0;
    d.stream = s.fields && s.pictures > 0;
    m_locked = d.stream ? m_locked + std::clamp(time - m_lastTime, 0.0, 1.0) : 0.0;
    m_lastTime = time;
    d.secondsLocked = m_locked;
    d.standard = m_config.am ? "AM-ATV" : "FM-ATV";
    d.modulation = !s.fields ? "" : s.colour ? "PAL" : "black and white";
    if (s.fields) {
        d.details = s.progressive ? "312 lines, not interlaced" : "625 lines";
        d.details += s.wide ? ", 16:9" : ", 4:3";
    }
    d.occupiedHz = m_config.occupiedHz();
    d.soundHz = m_soundHz;
    d.lost = m_lost;
    d.blocksGood = s.pictures;
    d.merDb = s.fields ? std::min(60.0, -20.0 * std::log10(std::max(1e-3, s.noise))) : 0.0;
    double at = m_signal;
    if (m_config.am)
        at = m_carrierHz;
    else if (s.lines) // half way between synchronisation and white
        at += (s.syncLevel + s.whiteLevel) / 2.0 * m_rate / kTau;
    d.offsetHz = m_config.mirrored ? -at : at;
    if (s.fields)
        for (size_t i = 0; i < s.line.size(); i++)
            d.points.emplace_back(float(i) / float(s.line.size() - 1) * 2.0f - 1.0f, s.line[i]);
    m_stats = std::move(d);
    m_fresh = true;
}

} // namespace

std::unique_ptr<Demodulator> createAnalogueDemodulator() { return std::make_unique<AnalogueDemodulator>(); }

} // namespace sdr4atv
