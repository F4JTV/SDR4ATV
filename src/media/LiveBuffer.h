// SPDX-License-Identifier: GPL-3.0-or-later
//
// Pictures and sound of a live source (camera, microphone, network stream) on
// their way to the encoder.
//
// The encoder does not ask for them at a steady pace: it follows the radio
// through the modulator, which takes the transport stream in blocks. On a narrow
// channel a block lasts a tenth of a second or more, so several pictures are
// asked for at once, then nothing for a while. Everything is therefore dated when
// it is captured, and the encoder gets what was captured at the time that each
// output picture stands for, a little in the past.
//
// The clocks of the camera, of the sound card and of the radio all differ. The
// reserve in the buffers behind the encoder and the delay are watched, and the
// programme runs up to 0.5 % faster or slower to keep them; the sound is
// resampled for that, so nothing is cut.
#pragma once

#include "FfmpegUtil.h"

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <limits>
#include <mutex>
#include <vector>

namespace sdr4atv {

class LiveBuffer
{
public:
    static constexpr double kNoTime = std::numeric_limits<double>::quiet_NaN();

    // Relation between the time stamps of a source and the steady clock, found
    // from the packets that arrive soonest. Pictures and sound of one stream
    // share one, separate devices have one each. For one capture thread.
    class Clock
    {
    public:
        double map(double stamp, double now);

    private:
        double m_offset = 0.0;
        bool m_known = false;
    };

    LiveBuffer(double picturesPerSecond, int audioRate);
    ~LiveBuffer();
    LiveBuffer(const LiveBuffer&) = delete;
    LiveBuffer& operator=(const LiveBuffer&) = delete;

    static double now(); // steady clock, seconds

    // ---- capture threads. The time is that of the capture (Clock::map), or
    // kNoTime: just now.
    void pushPicture(const AVFrame* frame, double time);
    void pushSound(const float* stereo, size_t frames, double time);
    void close(); // nobody waits any more

    // ---- encoder thread
    // Both wait for what is not captured yet: the buffers of the chain fill up
    // in real time before the transmission, and are the reserve afterwards.
    // A new reference to the picture for output picture n; null: none yet, or
    // the same as before
    AVFrame* picture(int64_t n);
    bool hasPicture() const { return m_shown; }
    double captureRate() const; // pictures per second that arrive lately, 0: none
    void sound(float* stereo, int frames);
    // How full the buffers behind the encoder are, 0 to 1
    void setReserve(double fill) { m_fill += (fill - m_fill) * 0.02; }
    int64_t waitNs() const { return m_waitNs; } // spent waiting for the source

    struct State {
        double headroom = 0.0; // least advance of the capture lately, s
        double rate = 1.0;
        uint64_t waits = 0, jumps = 0;
    };
    State state() const { return m_state; }

private:
    struct Picture {
        double time;
        AVFrame* frame;
    };
    double wanted(double t) const { return m_captureStart + (t - m_outputStart) * m_state.rate; }
    double newest(double nowT) const; // of what is still arriving
    bool alive(double last, double nowT) const { return last > 0.0 && nowT - last < 0.5; }
    void anchor(double t, double captured);
    void watch(double t, double headroom);
    void clearSound();

    const double m_period;
    const double m_rate;
    mutable std::mutex m_mutex;
    std::condition_variable m_arrived;
    bool m_closed = false;

    std::deque<Picture> m_pictures;
    double m_lastPicture = 0.0; // when it arrived
    double m_interval = 0.0;    // between two of them, on average
    bool m_shown = false;
    double m_shownTime = -1.0;

    std::deque<float> m_samples; // interleaved
    double m_soundEnd = 0.0;     // capture time of the end of m_samples
    double m_lastSound = 0.0;
    int64_t m_soundOut = 0;
    bool m_soundRunning = false;
    float m_fade = 0.0f;
    SwrContext* m_swr = nullptr;
    std::vector<float> m_converted, m_in;

    bool m_anchored = false;
    double m_outputStart = 0.0, m_captureStart = 0.0;
    double m_least = 1e9, m_windowEnd = 0.0;
    double m_fill = 1.0;
    int64_t m_waitNs = 0;
    State m_state;
};

} // namespace sdr4atv
