// SPDX-License-Identifier: GPL-3.0-or-later
#include "PalDecoder.h"

#include <algorithm>
#include <cstring>

namespace sdr4atv {

namespace {

constexpr double kBurst = 3.0 / 14.0; // amplitude of the colour burst, white = 1

double turns(double x) { return x - std::floor(x); }

uint32_t pack(float r, float g, float b)
{
    const auto c = [](float v) { return uint32_t(std::min(255.0f, std::max(0.0f, v * 255.0f + 0.5f))); };
    return 0xFF000000u | c(r) << 16 | c(g) << 8 | c(b);
}

} // namespace

void PalDecoder::configure(double sampleRate, double bandHz, double syncToWhite)
{
    m_syncToWhite = syncToWhite;
    m_rate = sampleRate;
    m_band = std::min(bandHz, 5.05e6);
    // 2.8 us long: a good megahertz from the pass band to the stop band
    m_line.design(std::min(0.48, m_band / m_rate), std::clamp(int(m_rate * 2.8e-6), 12, 128));
    double sum = 0.0;
    const double cut = 1.3e6 * kPoint * 1e-6;
    for (int k = 0; k < int(m_low.size()); k++) {
        const double t = k - 12;
        const double h = 2.0 * cut * sinc(2.0 * cut * t) * window(t / 13.0);
        m_low[size_t(k)] = float(h);
        sum += k < 12 ? 2.0 * h : h;
    }
    for (float& h : m_low)
        h = float(h / sum);
    m_rows.resize(kFieldRows);
    m_combX.resize(size_t(kFieldRows) * kPixels);
    m_combY.resize(size_t(kFieldRows) * kPixels);
    m_rgb.assign(size_t(kPixels) * kRows, 0xFF000000u);
    m_luma.assign(size_t(kPixels) * kRows, 0);
    m_before = m_luma;
    reset();
}

void PalDecoder::reset()
{
    m_x.clear();
    m_base = 0;
    m_searchFrom = 0;
    m_otherSign = false;
    m_cycles = kCycles;
    m_state = {};
    lose();
}

void PalDecoder::lose()
{
    m_locked = false;
    m_searchFrom = int64_t(m_pos);
    m_number = m_trust = m_since = m_short = 0;
    m_broad.fill(0.0f);
    m_seen = 0;
    m_tracking = false;
    m_pairs = 0;
    m_turn = 0.0;
    m_turnPower = 0.0;
    m_there[0] = m_there[1] = false;
    m_wideVotes = 0;
    m_variance = 1.0;
    m_state.lines = m_state.fields = m_state.colour = m_state.progressive = m_state.wide = false;
    m_state.line.clear();
}

void PalDecoder::feed(const float* x, size_t n, double time)
{
    m_time0 = time - double(m_base + int64_t(m_x.size())) / m_rate;
    m_x.insert(m_x.end(), x, x + n);
    const double period = m_rate * 64e-6;
    while (true) {
        const double end = double(m_base + int64_t(m_x.size()));
        if (!m_locked) {
            if (end - double(m_searchFrom) < 28.0 * period)
                break;
            if (!acquire())
                m_searchFrom += int64_t(8.0 * period);
            continue;
        }
        if (m_pos + 1.1 * m_period + m_line.reach() + us(5.0) >= end)
            break;
        line();
    }
    // what is behind stays for the windows that look back
    const int64_t keep = (m_locked ? int64_t(m_pos) : m_searchFrom) - int64_t(us(12.0)) - m_line.reach() - 2;
    if (keep - m_base > int64_t(16.0 * period)) {
        m_x.erase(m_x.begin(), m_x.begin() + std::ptrdiff_t(keep - m_base));
        m_base = keep;
    }
}

double PalDecoder::mean(double from, double to) const
{
    const int64_t a = std::max<int64_t>(m_base, int64_t(std::ceil(from)));
    const int64_t b = std::min<int64_t>(m_base + int64_t(m_x.size()), int64_t(std::floor(to)) + 1);
    double s = 0.0;
    for (int64_t i = a; i < b; i++)
        s += m_x[size_t(i - m_base)];
    return b > a ? s / double(b - a) : 0.0;
}

// Folds 26 lines on top of each other and looks for the pulse that each of them
// has: as deep before as after, 4.7 us long, with the picture on the other side
bool PalDecoder::acquire()
{
    constexpr int bins = 256, lines = 26;
    const double period = m_rate * 64e-6;
    std::vector<double> sum(bins, 0.0), power(bins, 0.0), count(bins, 0.0);
    const int step = std::max(1, int(m_rate / 4.2e6));
    const int64_t from = std::max(m_searchFrom, m_base);
    const int64_t n = int64_t(period * lines) / step;
    for (int64_t j = 0; j < n; j++) {
        const float* p = &m_x[size_t(from - m_base + j * step)];
        float a = 0.0f;
        for (int k = 0; k < step; k++)
            a += p[k];
        a /= float(step);
        const double at = turns((double(j) + 0.5) * step / period) * bins;
        const size_t b = size_t(at) % bins;
        sum[b] += a;
        power[b] += double(a) * a;
        count[b] += 1.0;
    }
    for (int b = 0; b < bins; b++) {
        const double c = std::max(1.0, count[size_t(b)]);
        sum[size_t(b)] /= c;
        power[size_t(b)] = std::max(0.0, power[size_t(b)] / c - sum[size_t(b)] * sum[size_t(b)]);
    }
    const auto average = [&](const std::vector<double>& v, double at, double a, double b) { // us after bin `at`
        double s = 0.0;
        const int i0 = int(std::lround(at + a * bins / 64.0)), i1 = int(std::lround(at + b * bins / 64.0));
        for (int i = i0; i <= i1; i++)
            s += v[size_t(((i % bins) + bins) % bins)];
        return s / (i1 - i0 + 1);
    };
    struct Candidate {
        double score = 0.0, at = 0.0, sync = 0.0, blank = 0.0;
    } best[2];
    for (int side = 0; side < 2; side++) {
        const double sign = side ? -1.0 : 1.0;
        for (int k = 0; k < bins; k++) {
            const double sync = sign * average(sum, k, 0.5, 4.2);
            const double after = sign * average(sum, k, 8.4, 9.8), before = sign * average(sum, k, -1.2, -0.4);
            const double d = std::min(after, before) - sync;
            if (d <= 0.0 || std::fabs(after - before) > 0.6 * d)
                continue;
            if (sign * average(sum, k, 11.0, 61.0) < after - 0.2 * d) // the picture is above black
                continue;
            const double spread = std::sqrt(average(power, k, 0.5, 4.2) + average(power, k, 8.4, 9.8));
            const double score = d / (spread + 0.1 * d + 1e-9);
            if (score > best[side].score)
                best[side] = { score, double(k), sync, (after + before) / 2.0 };
        }
    }
    int side = best[1].score > best[0].score;
    if (m_otherSign && best[side ^ 1].score > 0.8)
        side ^= 1;
    if (best[side].score < 1.2) // noise: about 0.5
        return false;
    const Candidate& c = best[side];
    m_sign = side ? -1.0 : 1.0;
    m_blank = c.blank;
    m_height = c.blank - c.sync;
    m_period = period;
    m_pos = double(from) + c.at / bins * period;
    if (m_pos < double(from) + us(12.0))
        m_pos += period;
    m_locked = true;
    m_seen = 0;
    m_found = 0.7;
    m_state.negative = m_sign < 0.0;
    return true;
}

// Leading edge of the synchronisation: first the place with the largest step
// from what is before to what comes after, which noise hardly moves, then the
// middle of the slope
bool PalDecoder::edge(double& at) const
{
    const double reach = us(m_seen < 60 ? 4.0 : 1.5);
    const int before = std::max(1, int(us(1.1))), after = std::max(2, int(us(2.0))), gap = int(us(0.12));
    const int64_t from = int64_t(m_pos - reach), to = int64_t(m_pos + reach);
    const float* x = sample(double(from));
    // Nothing of the picture counts: the end of a bright line is a step as well
    const double top = m_blank + 0.25 * m_height;
    const auto value = [&](const float* v) { return std::min(m_sign * double(*v), top); };
    double a = 0.0, b = 0.0;
    for (int k = 0; k < before; k++)
        a += value(x + k - gap - before);
    for (int k = 0; k < after; k++)
        b += value(x + k + gap);
    double most = 0.0;
    int64_t place = from;
    for (int64_t i = from; i <= to; i++, x++) {
        const double step = a / before - b / after;
        if (step > most) {
            most = step;
            place = i;
        }
        a += value(x - gap) - value(x - gap - before);
        b += value(x + gap + after) - value(x + gap);
    }
    if (most < 0.5 * m_height)
        return false;
    at = double(place) - 0.5;

    const int width = std::max(2, int(std::lround(us(0.3))));
    const int64_t around = int64_t(std::ceil(us(0.45)));
    const double level = m_blank - m_height / 2.0, shift = (width & 1) ? 0.0 : -0.5; // of the middle of the window
    x = sample(double(place - around)) - width / 2;
    double s = 0.0, last = 0.0, nearest = 1e9;
    for (int k = 0; k < width; k++)
        s += x[k];
    for (int64_t i = -around; i <= around; i++, x++) {
        const double v = m_sign * s / width;
        if (i > -around && last >= level && v < level) {
            const double p = double(i - 1) + (last - level) / (last - v) + shift;
            if (std::fabs(p) < std::fabs(nearest))
                nearest = p;
        }
        last = v;
        s += double(x[width]) - x[0];
    }
    if (nearest < 1e8)
        at = double(place) + nearest;
    return true;
}

void PalDecoder::levels()
{
    const bool usual = m_number == 0 || (m_number >= 7 && m_number <= 309) || (m_number >= 320 && m_number <= 621);
    if (!usual)
        return;
    const double sync = m_sign * mean(m_pos + us(1.0), m_pos + us(3.7));
    const double blank = m_sign * mean(m_pos + us(8.4), m_pos + us(9.9));
    const double height = blank - sync;
    if (height < 0.4 * m_height || height > 2.5 * m_height)
        return;
    const double k = m_seen < 100 ? 0.1 : 0.02;
    m_height += k * (height - m_height);
    m_blank += 0.2 * (blank - m_blank); // follows hum and the drift of the oscillators
    m_state.syncLevel = m_sign * (m_blank - m_height);
    m_state.blackLevel = m_sign * m_blank;
    m_state.whiteLevel = m_sign * (m_blank + m_height / m_syncToWhite);
}

// A field begins with five half lines that are nearly all synchronisation. In
// the first field they start with a line, in the second one in the middle of it.
void PalDecoder::vertical(bool firstHalf, float share)
{
    std::copy(m_broad.begin() + 1, m_broad.end(), m_broad.begin());
    m_broad.back() = share;
    m_since++;
    float wide = 0.0f;
    for (size_t k = 1; k <= 5; k++)
        wide += m_broad[k] / 5.0f;
    if (wide - std::max(m_broad[0], m_broad[6]) < 0.55f) {
        if (m_since > 1400) { // more than a picture without any
            m_since = 0;
            if (--m_trust < 0) {
                if (m_number == 0) { // these are not lines of a picture
                    m_otherSign = !m_otherSign;
                    m_found = 0.0;
                }
                m_number = 0;
            }
        }
        return;
    }
    const int number = firstHalf ? 316 : 3; // of the line that has just been seen
    const bool halves = m_since == 624 || m_since == 626;
    m_since = 0;
    m_otherSign = false;
    if (halves && number == 3) {
        m_short = std::min(m_short + 1, 8);
        if (m_short >= 3) {
            m_state.progressive = true;
            m_number = number;
            m_trust = 4;
            return;
        }
    } else {
        m_short = 0;
        m_state.progressive = false;
    }
    if (m_number == number) {
        m_trust = std::min(m_trust + 1, 6);
    } else if (m_number == 0 || --m_trust < 0) {
        m_number = number;
        m_trust = 1;
        m_there[0] = m_there[1] = false;
    }
}

void PalDecoder::line()
{
    // ---- where the line begins
    double at = m_pos;
    const bool found = edge(at);
    double error = 0.0;
    if (found) {
        error = std::clamp(at - m_pos, -us(4.0), us(4.0));
        if (m_seen < 8) // at once
            m_pos = at, error = 0.0;
    }
    m_found += (double(found) - m_found) * 0.02;
    m_seen++;
    levels();

    // ---- which one it is
    const auto share = [&](double from, double to) {
        const double v = m_sign * mean(m_pos + us(from), m_pos + us(to));
        return float(std::clamp((m_blank - v) / m_height, 0.0, 1.0));
    };
    const int before = m_number;
    vertical(true, share(8.5, 26.0));
    vertical(false, share(40.5, 58.0));
    if (before != m_number && before != 0 && !m_state.progressive)
        m_there[0] = m_there[1] = false;
    m_state.lines = m_seen > 40 && m_found > 0.55;
    m_state.fields = m_number > 0 && m_trust > 0;
    m_state.lineRate = m_rate / m_period;

    // ---- what is in it
    if (m_state.lines && m_state.fields) {
        const int l = m_number;
        if ((l >= 6 && l <= 22) || (l >= 318 && l <= 335)) {
            teletext();
        } else if (l >= 23 && l <= 310) {
            points();
            if (l == 23) {
                m_start = m_time0 + m_pos / m_rate;
                widescreen();
            }
            picture(0, l - 23);
        } else if (l == 311) {
            fieldDone(0);
        } else if (l >= 336 && l <= 623) {
            points();
            picture(1, l - 336);
        } else if (l == 624) {
            fieldDone(1);
        }
    }
    if (m_number > 0)
        m_number = m_number % 625 + 1;

    // ---- on to the next one
    const double kp = m_seen < 60 ? 0.4 : 0.12, ki = m_seen < 60 ? 0.02 : 0.003;
    const double step = m_period + kp * error;
    m_phase = turns(m_phase + m_cycles * step / m_period);
    m_pos += step;
    m_period = std::clamp(m_period + ki * error, m_rate * 63.4e-6, m_rate * 64.6e-6);
    m_count++;
    if (m_found < 0.3)
        lose();
}

// The line at 945 points, whatever the sample rate, black = 0 and white = 1
void PalDecoder::points()
{
    const double start = m_pos + us(kPointZero) - double(m_base), step = m_period / kGrid;
    const float k = float(m_sign * m_syncToWhite / m_height), offset = float(-m_blank * m_syncToWhite / m_height);
    for (int i = 14; i < kGrid; i++)
        m_y[size_t(i)] = m_line.at(m_x.data(), start + i * step) * k + offset;
    // The noise, where the line should be flat
    double variance = 0.0;
    for (const auto& w : { std::pair<int, int>{ 17, 50 }, { 124, 144 } }) {
        double s = 0.0, p = 0.0;
        for (int i = w.first; i < w.second; i++) {
            s += m_y[size_t(i)];
            p += double(m_y[size_t(i)]) * m_y[size_t(i)];
        }
        const double n = w.second - w.first;
        variance += (p - s * s / n) / (n - 1.0) / 2.0;
    }
    m_variance += (variance - m_variance) * (m_variance >= 1.0 ? 1.0 : 0.005);
    m_state.noise = std::sqrt(m_variance);
}

// The burst of each line tells the phase of the colour subcarrier, and which
// way V is turned in this line: the mean of two bursts is on the -U axis
void PalDecoder::burst()
{
    if (std::fabs(m_cycles - m_tableCycles) > 1e-4) {
        m_tableCycles = m_cycles;
        for (int i = 0; i < kGrid; i++) {
            const double a = -kTau * turns(m_cycles * i / kGrid);
            m_tableX[size_t(i)] = float(std::cos(a));
            m_tableY[size_t(i)] = float(std::sin(a));
        }
    }
    const double a = -kTau * m_phase;
    const float rx = float(std::cos(a)), ry = float(std::sin(a));
    for (int i = 0; i < kGrid; i++) {
        const float y = 2.0f * m_y[size_t(i)];
        m_mixX[size_t(i)] = y * (m_tableX[size_t(i)] * rx - m_tableY[size_t(i)] * ry);
        m_mixY[size_t(i)] = y * (m_tableX[size_t(i)] * ry + m_tableY[size_t(i)] * rx);
    }
    constexpr int from = 87, to = 111; // 5.9 to 7.6 us, 7.2 cycles
    double level = 0.0;
    for (int i = from; i < to; i++)
        level += m_y[size_t(i)] / double(to - from);
    std::complex<double> b = 0.0;
    for (int i = from; i < to; i++) {
        const double y = 2.0 * (m_y[size_t(i)] - level) / double(to - from), x = m_tableX[size_t(i)], z = m_tableY[size_t(i)];
        b += std::complex<double>(y * (x * rx - z * ry), y * (x * ry + z * rx));
    }

    const bool follows = m_burstLine == m_count - 1;
    const std::complex<double> pair = (b + m_lastBurst) / std::sqrt(2.0), last = m_lastPair;
    const bool pairFollows = m_pairLine == m_count - 1;
    const double size = (std::abs(b) + std::abs(m_lastBurst)) / 2.0;
    m_lastBurst = b;
    m_burstLine = m_count;
    if (!follows)
        return;
    m_lastPair = pair;
    m_pairLine = m_count;
    if (!m_tracking) {
        // How much the phase advances from line to line, with a free oscillator
        if (!pairFollows)
            return;
        m_turn += pair * std::conj(last);
        m_turnPower += std::norm(pair);
        if (++m_pairs < 60)
            return;
        const bool clear = std::abs(m_turn) > 0.5 * m_turnPower && m_turnPower / m_pairs > 0.02 * 0.02;
        if (clear) {
            m_cycles += std::arg(m_turn) / kTau;
            if (std::fabs(m_cycles - kCycles) > 0.3)
                m_cycles = kCycles;
            m_phase = turns(m_phase + std::arg(pair) / kTau - 0.25);
            m_tracking = true;
            m_axis = std::complex<double>(0.0, size) * 0.5;
            m_burstSize = size;
            m_switch = 0.0;
            m_burstLine = m_pairLine = -10; // measured with the previous phase
        }
        m_pairs = 0;
        m_turn = 0.0;
        m_turnPower = 0.0;
        return;
    }
    m_axis += (pair - m_axis) * 0.03;
    m_burstSize += (size - m_burstSize) * 0.03;
    m_switch += (((m_count & 1) ? 1.0 : -1.0) * b.real() / (std::abs(b) + 1e-9) - m_switch) * 0.03;
    const double error = std::arg(pair * std::complex<double>(0.0, -1.0)) / kTau;
    m_phase = turns(m_phase + 0.06 * error);
    m_cycles += 0.0008 * error;
    const double steady = std::abs(m_axis) / (m_burstSize + 1e-9);
    if (steady < 0.25 || std::fabs(m_cycles - kCycles) > 0.4) {
        m_tracking = false;
        m_state.colour = false;
        m_cycles = kCycles;
    } else if (steady > 0.6 && m_burstSize > 0.03 && std::fabs(m_switch) > 0.35) {
        m_state.colour = true;
    } else if (steady < 0.4 || m_burstSize < 0.02) {
        m_state.colour = false;
    }
}

void PalDecoder::picture(int field, int row)
{
    burst();
    Row& r = m_rows[size_t(row)];
    std::copy_n(m_y.begin() + kFirst, kPixels, r.y.begin());
    r.there = true;
    r.colour = m_state.colour && m_tracking;
    if (r.colour) {
        r.turn = ((m_count & 1) ? m_switch : -m_switch) > 0.0 ? 1.0f : -1.0f;
        const float* x = &m_mixX[kFirst];
        const float* y = &m_mixY[kFirst];
        float cx[kPixels] = {}, cy[kPixels] = {};
        const int reach = int(m_low.size()) - 1;
        for (int k = 0; k < reach; k++) {
            const float h = m_low[size_t(k)];
            const float *x0 = x - reach + k, *x1 = x + reach - k, *y0 = y - reach + k, *y1 = y + reach - k;
            for (int i = 0; i < kPixels; i++) {
                cx[i] += h * (x0[i] + x1[i]);
                cy[i] += h * (y0[i] + y1[i]);
            }
        }
        const double a = kTau * m_phase;
        const float rx = float(std::cos(a)), ry = float(std::sin(a)), middle = m_low[size_t(reach)], turn = r.turn;
        const float *tx = &m_tableX[kFirst], *ty = &m_tableY[kFirst];
        for (int i = 0; i < kPixels; i++) {
            r.cx[size_t(i)] = turn * (cx[i] + middle * x[i]);
            r.cy[size_t(i)] = cy[i] + middle * y[i];
            r.wx[size_t(i)] = tx[i] * rx + ty[i] * ry; // the subcarrier itself
            r.wy[size_t(i)] = tx[i] * ry - ty[i] * rx;
        }
    }
    if (field == 0 && row == 130) { // for the display
        m_state.line.resize(kGrid / 3);
        for (size_t i = 0; i < m_state.line.size(); i++)
            m_state.line[i] = (m_y[3 * i] + m_y[3 * i + 1] + m_y[3 * i + 2]) / 3.0f;
    }
}

// The subcarrier is upside down two lines further on: the mean of a line with
// those has the colour, without the fine details of the picture. Where these two
// differ, the colour changes from line to line, and the line has to do alone.
void PalDecoder::render(int field)
{
    for (int k = 0; k < kFieldRows; k++) {
        const Row& r = m_rows[size_t(k)];
        float* ox = &m_combX[size_t(k) * kPixels];
        float* oy = &m_combY[size_t(k) * kPixels];
        if (!r.there || !r.colour) {
            std::fill_n(ox, kPixels, 0.0f);
            std::fill_n(oy, kPixels, 0.0f);
            continue;
        }
        const Row* up = k >= 2 ? &m_rows[size_t(k - 2)] : nullptr;
        const Row* down = k + 2 < kFieldRows ? &m_rows[size_t(k + 2)] : nullptr;
        if (!up || !up->colour || !up->there)
            up = down;
        if (!down || !down->colour || !down->there)
            down = up;
        if (!up || !up->colour || !up->there) {
            std::copy(r.cx.begin(), r.cx.end(), ox);
            std::copy(r.cy.begin(), r.cy.end(), oy);
            continue;
        }
        for (size_t i = 0; i < size_t(kPixels); i++) {
            const float dx = up->cx[i] - down->cx[i], dy = up->cy[i] - down->cy[i];
            const float mx = 0.5f * r.cx[i] + 0.25f * (up->cx[i] + down->cx[i]);
            const float my = 0.5f * r.cy[i] + 0.25f * (up->cy[i] + down->cy[i]);
            const float apart = (dx * dx + dy * dy) * 150.0f;
            const float alone = apart < 1.0f ? apart : 1.0f;
            ox[i] = mx + alone * (r.cx[i] - mx);
            oy[i] = my + alone * (r.cy[i] - my);
        }
    }
    const float gain = float(std::clamp(kBurst / std::max(0.01, m_burstSize), 0.4, 4.0));
    for (int k = 0; k < kFieldRows; k++) {
        const Row& r = m_rows[size_t(k)];
        uint32_t* out = &m_rgb[size_t(2 * k + field) * kPixels];
        uint8_t* luma = &m_luma[size_t(2 * k + field) * kPixels];
        if (!r.there) {
            std::fill_n(out, kPixels, 0xFF000000u);
            std::fill_n(luma, kPixels, uint8_t(0));
            continue;
        }
        const float* cx = &m_combX[size_t(k) * kPixels];
        const float* cy = &m_combY[size_t(k) * kPixels];
        const float* ux = k > 0 ? cx - kPixels : cx;
        const float* uy = k > 0 ? cy - kPixels : cy;
        const float* dx = k + 1 < kFieldRows ? cx + kPixels : cx;
        const float* dy = k + 1 < kFieldRows ? cy + kPixels : cy;
        float line[kPixels], u[kPixels], v[kPixels];
        for (size_t i = 0; i < size_t(kPixels); i++) {
            line[i] = r.colour ? r.y[i] - (r.turn * cx[i] * r.wx[i] - cy[i] * r.wy[i]) : r.y[i];
            // over three lines: errors of phase cancel out
            v[i] = gain * (0.5f * cx[i] + 0.25f * (ux[i] + dx[i]));
            u[i] = -gain * (0.5f * cy[i] + 0.25f * (uy[i] + dy[i]));
        }
        for (size_t i = 0; i < size_t(kPixels); i++) {
            const float y = line[i];
            out[i] = pack(y + 1.140f * v[i], y - 0.395f * u[i] - 0.581f * v[i], y + 2.032f * u[i]);
            luma[i] = uint8_t(std::min(255.0f, std::max(0.0f, y * 255.0f)));
        }
    }
}

void PalDecoder::fieldDone(int field)
{
    render(field);
    for (Row& r : m_rows)
        r.there = false;
    if (m_state.progressive) {
        // one field in two, its lines doubled
        if (++m_fieldCount & 1)
            return;
        for (int row = 1; row < kRows; row += 2) {
            const uint32_t* a = &m_rgb[size_t(row - 1) * kPixels];
            const uint32_t* b = row + 1 < kRows ? a + 2 * kPixels : a;
            uint32_t* o = &m_rgb[size_t(row) * kPixels];
            for (int i = 0; i < kPixels; i++)
                o[i] = (a[i] & 0xFEFEFEFEu) / 2 + (b[i] & 0xFEFEFEFEu) / 2;
        }
        deliver();
        return;
    }
    m_there[field] = true;
    if (field == 1 && m_there[0]) {
        weave();
        deliver();
        m_there[0] = m_there[1] = false;
    }
}

// Two fields make a picture. Where something has moved between them, the lines
// of the first one are replaced by what is between those of the second one.
void PalDecoder::weave()
{
    for (int row = 2; row + 1 < kRows; row += 2) {
        const uint8_t* y = &m_luma[size_t(row) * kPixels];
        const uint8_t* old = &m_before[size_t(row) * kPixels];
        uint32_t* o = &m_rgb[size_t(row) * kPixels];
        for (int i = 0; i < kPixels; i++) {
            const int c = y[i], a = y[i - kPixels], b = y[i + kPixels];
            const bool teeth = (c - a) * (c - b) > 150;
            if (teeth && (std::abs(c - old[i]) > 14 || std::abs(a - old[i - kPixels]) > 14 ||
                          std::abs(b - old[i + kPixels]) > 14))
                o[i] = 0xFF000000u | ((o[i - kPixels] & 0xFEFEFEu) / 2 + (o[i + kPixels] & 0xFEFEFEu) / 2);
        }
    }
    m_before = m_luma;
}

void PalDecoder::deliver()
{
    m_state.pictures++;
    if (!m_out || !m_out->picture)
        return;
    // Line 23 carries the signalling before the picture begins, line 623 ends in
    // the middle
    std::copy_n(&m_rgb[2 * kPixels], 480, m_rgb.begin());
    std::copy_n(&m_rgb[size_t(kRows - 3) * kPixels + kPixels / 2], kPixels / 2,
                &m_rgb[size_t(kRows - 1) * kPixels + kPixels / 2]);
    AnaloguePicture p;
    p.time = m_start;
    p.height = kRows;
    if (!m_state.wide) {
        p.width = kPixels;
        p.pixels = m_rgb;
    } else {
        p.width = 1024;
        p.pixels.resize(size_t(p.width) * kRows);
        for (int row = 0; row < kRows; row++) {
            const uint32_t* in = &m_rgb[size_t(row) * kPixels];
            uint32_t* out = &p.pixels[size_t(row) * 1024];
            for (int i = 0; i < 1024; i++) {
                const int at = std::max(0, i * 96 * 2 + 96 - 128); // pixel centres, 1/256 of an input pixel
                const int k = std::min(kPixels - 1, at >> 8), l = std::min(kPixels - 1, k + 1);
                const uint32_t f = uint32_t(at & 255), g = 256 - f;
                const uint32_t rb = ((in[k] & 0xFF00FF) * g + (in[l] & 0xFF00FF) * f) >> 8 & 0xFF00FF;
                const uint32_t gr = ((in[k] & 0x00FF00) * g + (in[l] & 0x00FF00) * f) >> 8 & 0x00FF00;
                out[i] = 0xFF000000u | rb | gr;
            }
        }
    }
    m_out->picture(std::move(p));
}

// ITU-R BT.653, system B: 45 bytes at 444 times the line frequency, of which 16
// bits of clock and a framing code
void PalDecoder::teletext()
{
    if (!m_out || !m_out->teletext || m_band < 3.4e6)
        return;
    static constexpr int8_t head[24] = { 1, -1, 1, -1, 1, -1, 1, -1, 1, -1, 1, -1,
                                         1, -1, 1, -1, 1, 1, 1, -1, -1, 1, -1, -1 };
    constexpr int fine = 8, places = 256; // eighths of a bit, 9.2 to 13.8 us
    const double bit = m_period / 444.0, from = m_pos + us(9.2) - double(m_base);
    float y[places + 24 * fine];
    for (int i = 0; i < places + 24 * fine; i++)
        y[i] = m_line.at(m_x.data(), from + i * bit / fine);
    int best = -1;
    float most = 0.0f, middle = 0.0f;
    float score[places] = {};
    for (int p = 0; p < places; p++) {
        float s = 0.0f, sum = 0.0f, power = 0.0f;
        for (int k = 0; k < 24; k++) {
            const float v = y[p + k * fine];
            s += v * head[k];
            sum += v;
            power += v * v;
        }
        score[p] = float(m_sign) * s / 24.0f;
        const float spread = std::sqrt(std::max(0.0f, power / 24.0f - sum * sum / 576.0f));
        if (score[p] > 0.78f * spread && score[p] > most) {
            most = score[p];
            middle = sum / 24.0f;
            best = p;
        }
    }
    if (best < 1 || best + 1 >= places || most * m_syncToWhite < 0.08 * m_height)
        return;
    const float a = score[best - 1], b = score[best], c = score[best + 1], bend = a - 2.0f * b + c;
    const double at = from + (best + (bend < 0.0f ? 0.5f * (a - c) / bend : 0.0f)) * bit / fine + 24.0 * bit;
    std::array<uint8_t, 42> packet{};
    for (int k = 0; k < 336; k++)
        if (float(m_sign) * (m_line.at(m_x.data(), at + k * bit) - middle) > 0.0f)
            packet[size_t(k >> 3)] |= uint8_t(1u << (k & 7));
    m_state.textPackets++;
    m_out->teletext(packet, m_time0 + m_pos / m_rate);
}

// ETSI EN 300 294: 137 elements of 200 ns on line 23; the first four bits, six
// elements each, tell the shape of the picture
void PalDecoder::widescreen()
{
    static const char start[] = "11111000111000111000111000111000111100011110000011111";
    constexpr int known = 53;
    const double element = us(0.2), from = m_pos + us(10.4) - double(m_base);
    double most = 0.0, place = 0.0, middle = 0.0;
    for (int p = 0; p < 30; p++) { // 10.4 to 11.9 us, in quarters of an element
        const double at = from + p * element / 4.0;
        double s = 0.0, sum = 0.0, power = 0.0;
        for (int k = 0; k < known; k++) {
            const double v = m_sign * m_line.at(m_x.data(), at + (k + 0.5) * element);
            s += start[k] == '1' ? v : -v;
            sum += v;
            power += v * v;
        }
        int ones = 0;
        for (int k = 0; k < known; k++)
            ones += start[k] == '1';
        const double average = sum / known, spread = std::sqrt(std::max(0.0, power / known - average * average));
        s = (s - average * (2 * ones - known)) / known;
        if (s > 0.7 * spread && s > most) {
            most = s;
            place = at;
            middle = average;
        }
    }
    int shape = -1;
    if (most > 0.1 * m_height) {
        shape = 0;
        for (int b = 0; b < 4; b++) {
            double s = 0.0;
            for (int k = 0; k < 6; k++)
                s += (k < 3 ? 1.0 : -1.0) *
                     (m_sign * m_line.at(m_x.data(), place + (known + 6 * b + k + 0.5) * element) - middle);
            shape |= int(s > 0.0) << b;
        }
    }
    const bool wide = shape == 0x7; // 16:9, the whole height
    m_wideVotes = std::clamp(m_wideVotes + (wide ? 1 : -1), 0, 6);
    if (m_wideVotes >= 4)
        m_state.wide = true;
    else if (m_wideVotes == 0)
        m_state.wide = false;
}

} // namespace sdr4atv
