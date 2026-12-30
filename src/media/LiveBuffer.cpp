// SPDX-License-Identifier: GPL-3.0-or-later
#include "LiveBuffer.h"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace sdr4atv {

namespace {
constexpr double kDelay = 0.30;      // behind the capture, after a jump
constexpr double kFirst = 4.0;       // to open the camera
constexpr double kReserve = 0.04;    // advance of the capture that is enough
constexpr double kFill = 0.7;        // of the buffers behind the encoder
constexpr double kMaxDelay = 1.5;    // beyond: start again
constexpr double kKept = 2.0;        // seconds held at most
constexpr double kMaxPatience = 0.4; // for a late picture, s
constexpr double kMaxStretch = 0.005;
constexpr double kSoundJump = 0.08;  // larger errors are not stretched away
constexpr double kWindow = 2.0;
} // namespace

double LiveBuffer::now()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

double LiveBuffer::Clock::map(double stamp, double nowT)
{
    if (std::isnan(stamp))
        return kNoTime;
    const double offset = nowT - stamp;
    if (!m_known || offset < m_offset || offset > m_offset + 1.0) // sooner than ever, or another time base
        m_offset = offset;
    else
        m_offset += (offset - m_offset) * 0.002; // the clocks drift
    m_known = true;
    return stamp + m_offset;
}

LiveBuffer::LiveBuffer(double picturesPerSecond, int audioRate)
    : m_period(1.0 / picturesPerSecond), m_rate(audioRate)
{
    AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO;
    if (swr_alloc_set_opts2(&m_swr, &stereo, AV_SAMPLE_FMT_FLT, audioRate, &stereo, AV_SAMPLE_FMT_FLT, audioRate, 0,
                            nullptr) >= 0) {
        av_opt_set_int(m_swr, "flags", SWR_FLAG_RESAMPLE, 0); // even at the same rate: for the stretching
        if (swr_init(m_swr) < 0)
            swr_free(&m_swr);
    }
}

LiveBuffer::~LiveBuffer()
{
    for (auto& p : m_pictures)
        av_frame_free(&p.frame);
    swr_free(&m_swr);
}

// ------------------------------------------------------------------- capture

void LiveBuffer::pushPicture(const AVFrame* frame, double time)
{
    AVFrame* ref = av_frame_clone(frame);
    if (!ref)
        return;
    const double t = now();
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        if (std::isnan(time) || time > t)
            time = t;
        if (!m_pictures.empty() && time <= m_pictures.back().time)
            time = m_pictures.back().time + 1e-4;
        m_pictures.push_back({ time, ref });
        if (const double dt = t - m_lastPicture; dt < 1.5)
            m_interval = m_interval > 0.0 ? m_interval + (dt - m_interval) * 0.05 : dt;
        m_lastPicture = t;
        while (m_pictures.size() > 1 && m_pictures.back().time - m_pictures.front().time > kKept) {
            av_frame_free(&m_pictures.front().frame);
            m_pictures.pop_front();
        }
    }
    m_arrived.notify_all();
}

double LiveBuffer::captureRate() const
{
    std::lock_guard<std::mutex> lk(m_mutex);
    return m_interval > 0.0 && now() - m_lastPicture < 2.0 ? 1.0 / m_interval : 0.0;
}

void LiveBuffer::pushSound(const float* stereo, size_t frames, double time)
{
    if (frames == 0)
        return;
    const double t = now(), length = double(frames) / m_rate;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        // The samples are counted: far steadier than their arrival, which only
        // serves to follow the clock of the sound card
        const double measured = std::isnan(time) ? t : std::min(time + length, t);
        const double error = measured - (m_soundEnd + length);
        if (!alive(m_lastSound, t) || std::fabs(error) > 0.25)
            m_soundEnd = measured;
        else if (error < 0.0 && std::isnan(time))
            m_soundEnd = measured; // cannot be later than now
        else
            m_soundEnd += length + error * (std::isnan(time) ? 0.005 : 0.2);
        m_lastSound = t;
        m_samples.insert(m_samples.end(), stereo, stereo + 2 * frames);
        const size_t most = size_t(kKept * m_rate) * 2;
        if (m_samples.size() > most)
            m_samples.erase(m_samples.begin(), m_samples.end() - std::ptrdiff_t(most));
    }
    m_arrived.notify_all();
}

void LiveBuffer::close()
{
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_closed = true;
    }
    m_arrived.notify_all();
}

// ------------------------------------------------------------------- encoder

double LiveBuffer::newest(double nowT) const
{
    double t = 1e18;
    if (alive(m_lastPicture, nowT) && !m_pictures.empty())
        t = m_pictures.back().time;
    if (alive(m_lastSound, nowT))
        t = std::min(t, m_soundEnd);
    return t < 1e17 ? t : nowT;
}

void LiveBuffer::anchor(double t, double captured)
{
    m_outputStart = t;
    m_captureStart = captured;
    m_anchored = true;
    m_state.rate = 1.0;
    m_least = 1e9;
    m_windowEnd = t + kWindow;
}

// Normal state: the encoder waits for the capture, and the buffers behind it are
// well filled. Too late behind the capture: a little faster. Buffers running low,
// because the radio is faster than the camera: a little slower.
void LiveBuffer::watch(double t, double headroom)
{
    m_least = std::min(m_least, headroom);
    if (t < m_windowEnd)
        return;
    const double c = wanted(t);
    m_outputStart = t;
    m_captureStart = c;
    m_state.headroom = m_least;
    const double late = std::max(0.0, m_least - kReserve), low = std::max(0.0, kFill - m_fill);
    m_state.rate = 1.0 + std::clamp(late * 0.02 - low * 0.025, -kMaxStretch, kMaxStretch);
    m_least = 1e9;
    m_windowEnd = t + kWindow;
}

AVFrame* LiveBuffer::picture(int64_t n)
{
    std::unique_lock<std::mutex> lk(m_mutex);
    const double t = double(n) * m_period;
    double nowT = now();
    const auto wait = [&] {
        m_arrived.wait_for(lk, std::chrono::milliseconds(20));
        const double later = now();
        m_waitNs += int64_t((later - nowT) * 1e9);
        nowT = later;
    };
    if (!m_anchored) {
        for (const double limit = nowT + kFirst; !m_closed && m_pictures.empty() && nowT < limit;)
            wait();
        anchor(t, m_pictures.empty() ? nowT : m_pictures.front().time);
    } else if (newest(nowT) - wanted(t) > kMaxDelay) { // the encoder was held up
        m_state.jumps++;
        anchor(t, newest(nowT) - kDelay);
    }
    const double c = wanted(t);
    watch(t, newest(nowT) - c);
    if (m_pictures.empty())
        return nullptr;
    bool waited = false;
    for (const double limit = nowT + kMaxPatience;
         !m_closed && alive(m_lastPicture, nowT) && m_pictures.back().time < c && nowT < limit; waited = true)
        wait();
    m_state.waits += waited;
    // The one captured closest to that time. Between two that are about as close,
    // the one after the last: at equal rates, no repeated and skipped pictures
    // when the output falls halfway.
    size_t best = 0;
    while (best + 1 < m_pictures.size() &&
           std::fabs(m_pictures[best + 1].time - c) <= std::fabs(m_pictures[best].time - c))
        best++;
    if (m_shown && best != 1 && best <= 2 && m_pictures.size() > 1 && m_pictures[0].time == m_shownTime &&
        std::fabs(m_pictures[1].time - c) < 0.7 * (m_pictures[1].time - m_pictures[0].time))
        best = 1;
    for (; best > 0; best--) {
        av_frame_free(&m_pictures.front().frame);
        m_pictures.pop_front();
    }
    const Picture& p = m_pictures.front();
    if (m_shown && p.time == m_shownTime)
        return nullptr;
    m_shown = true;
    m_shownTime = p.time;
    return av_frame_clone(p.frame);
}

void LiveBuffer::clearSound()
{
    m_converted.clear();
    m_soundRunning = false;
    m_fade = 0.0f;
}

void LiveBuffer::sound(float* stereo, int frames)
{
    std::unique_lock<std::mutex> lk(m_mutex);
    const double t = double(m_soundOut) / m_rate;
    m_soundOut += frames;
    const size_t need = size_t(frames) * 2;
    double nowT = now();
    if (!m_anchored || !m_swr || !alive(m_lastSound, nowT)) {
        std::fill(stereo, stereo + need, 0.0f);
        clearSound();
        return;
    }
    const double c = wanted(t);
    // Positive: the samples waiting here are older than wanted
    const double pending = double(m_converted.size() / 2) / m_rate;
    double error = c - (m_soundEnd - double(m_samples.size() / 2) / m_rate - pending);
    if (!m_soundRunning || std::fabs(error) > kSoundJump) {
        m_state.jumps += m_soundRunning;
        clearSound();
        error += pending;
        if (error > 0.0) {
            const size_t old = std::min(m_samples.size(), size_t(error * m_rate) * 2);
            m_samples.erase(m_samples.begin(), m_samples.begin() + std::ptrdiff_t(old));
        } else {
            m_samples.insert(m_samples.begin(), size_t(-error * m_rate) * 2, 0.0f);
        }
        error = 0.0;
        m_soundRunning = true;
    }
    // More than one output second per second of capture when the error is negative
    const double speed = m_state.rate * (1.0 + std::clamp(error * 0.1, -kMaxStretch, kMaxStretch));
    swr_set_compensation(m_swr, int(std::lround((1.0 / speed - 1.0) * m_rate)), int(m_rate));

    const double limit = nowT + kMaxPatience;
    while (m_converted.size() < need) {
        const size_t take = std::min<size_t>(m_samples.size() / 2, 512);
        if (take == 0) {
            if (m_closed || nowT >= limit || !alive(m_lastSound, nowT))
                break;
            m_arrived.wait_for(lk, std::chrono::milliseconds(20));
            const double later = now();
            m_waitNs += int64_t((later - nowT) * 1e9);
            nowT = later;
            continue;
        }
        m_in.assign(m_samples.begin(), m_samples.begin() + std::ptrdiff_t(take * 2));
        m_samples.erase(m_samples.begin(), m_samples.begin() + std::ptrdiff_t(take * 2));
        const size_t at = m_converted.size();
        m_converted.resize(at + (take + 64) * 2);
        uint8_t* out = reinterpret_cast<uint8_t*>(m_converted.data() + at);
        const uint8_t* in = reinterpret_cast<const uint8_t*>(m_in.data());
        const int got = swr_convert(m_swr, &out, int(take + 64), &in, int(take));
        m_converted.resize(at + size_t(std::max(0, got)) * 2);
    }
    const size_t have = std::min(need, m_converted.size());
    std::copy(m_converted.begin(), m_converted.begin() + std::ptrdiff_t(have), stereo);
    std::fill(stereo + have, stereo + need, 0.0f);
    m_converted.erase(m_converted.begin(), m_converted.begin() + std::ptrdiff_t(have));
    if (have < need) {
        m_state.jumps++;
        clearSound();
    }
    // no click at the start
    for (size_t i = 0; i < have && m_fade < 1.0f; i += 2) {
        stereo[i] *= m_fade;
        stereo[i + 1] *= m_fade;
        m_fade = std::min(1.0f, m_fade + float(100.0 / m_rate));
    }
}

} // namespace sdr4atv
