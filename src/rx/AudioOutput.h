// SPDX-License-Identifier: GPL-3.0-or-later
//
// Sound card output (miniaudio: PulseAudio / ALSA, WASAPI, AAudio), 48 kHz
// stereo, with the programme time of what is being heard: the master clock of
// the picture.
#pragma once

#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace sdr4atv {

// Between two times of a programme, s: they start again at zero after 26.5 hours
inline double timeBetween(double from, double to) { return std::remainder(to - from, 8589934592.0 / 90000.0); }

struct AudioDeviceInfo {
    std::string id, name;
};

class AudioOutput
{
public:
    static constexpr int kRate = 48000;

    AudioOutput();
    ~AudioOutput();

    static std::vector<AudioDeviceInfo> devices();

    // Empty identifier: default output of the system. False when there is no
    // sound card; the time then follows the system clock.
    bool open(const std::string& deviceId, std::string& error);
    void close();

    // Interleaved stereo; pts: programme time of the first frame (s); lost:
    // packets were lost just before
    void write(const float* stereo, size_t frames, double pts, bool lost = false);
    void flush();
    double buffered() const; // s, waiting
    // Programme time being heard. False while nothing plays (buffering).
    bool clock(double& pts) const;
    // How much to have in reserve before the sound starts; once the clock of
    // the programme is known (arrival()), how far behind it the sound plays
    double target() const { return m_target; }
    // Clock of the programme (PCR) at what has just been received, s. The sound
    // starts when it is `behind` later than the first piece: transmitters send
    // sound and picture more or less in advance, and only this clock tells when
    // the last of them will be there.
    void arrival(double streamTime, double behind);
    void forgetArrival(); // the programme has no usable clock
    // hold(): does not start before wantReserve(), which tells how much to
    // have in reserve before (no effect once the sound plays)
    void hold();
    void wantReserve(double seconds);
    void setVolume(double v) { m_volume = float(v); }
    void setMuted(bool m) { m_muted = m; }
    uint64_t gaps() const { return m_gaps; }
    double level() const { return m_level; } // peak of the last moments, 0..1

    void render(float* out, size_t frames); // sound card thread

private:
    void startIfReady(); // m_mutex is held
    struct Device;
    std::unique_ptr<Device> m_device;
    mutable std::mutex m_mutex;
    std::vector<float> m_ring; // stereo frames
    size_t m_head = 0, m_count = 0; // frames
    size_t m_dry = 0;       // frames of silence played since the reserve ran out
    double m_endPts = 0.0;  // programme time after the last frame written
    bool m_playing = false, m_hold = false;
    bool m_timed = false;      // m_arrival is known
    double m_arrival = 0.0;
    double m_lastRender = 0.0; // steady clock, s
    double m_deviceDelay = 0.0;
    double m_target = 0.35;
    std::atomic<float> m_volume{ 1.0f };
    std::atomic<bool> m_muted{ false };
    std::atomic<uint64_t> m_gaps{ 0 };
    std::atomic<float> m_level{ 0.0f };
};

} // namespace sdr4atv
