// SPDX-License-Identifier: GPL-3.0-or-later
#include "AudioOutput.h"
#include "../core/ThreadUtil.h"

#include <miniaudio.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <thread>

namespace sdr4atv {

namespace {

constexpr size_t kRingSeconds = 6;
constexpr double kMaxTarget = 1.6;
constexpr double kMaxHole = 2.5; // s of sound that can be missing in a reception that goes on

double steadyNow()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

std::string idText(const ma_device_id& id)
{
    static const char hex[] = "0123456789abcdef";
    std::string s;
    const auto* p = reinterpret_cast<const uint8_t*>(&id);
    size_t n = sizeof(id);
    while (n > 0 && p[n - 1] == 0)
        n--;
    for (size_t i = 0; i < n; i++) {
        s += hex[p[i] >> 4];
        s += hex[p[i] & 15];
    }
    return s;
}

} // namespace

struct AudioOutput::Device {
    ma_context context{};
    ma_device device{};
    bool contextOk = false, deviceOk = false;
    // without a sound card: a thread that takes the sound at the right speed
    std::thread silent;
    std::atomic<bool> stop{ false };

    ~Device()
    {
        stop = true;
        if (silent.joinable())
            silent.join();
        if (deviceOk)
            ma_device_uninit(&device);
        if (contextOk)
            ma_context_uninit(&context);
    }
};

static void dataCallback(ma_device* d, void* out, const void*, ma_uint32 frames)
{
    static_cast<AudioOutput*>(d->pUserData)->render(static_cast<float*>(out), frames);
}

AudioOutput::AudioOutput() : m_ring(kRingSeconds * kRate * 2) {}

AudioOutput::~AudioOutput() { close(); }

std::vector<AudioDeviceInfo> AudioOutput::devices()
{
    std::vector<AudioDeviceInfo> out;
    ma_context context;
    if (ma_context_init(nullptr, 0, nullptr, &context) != MA_SUCCESS)
        return out;
    ma_device_info* play = nullptr;
    ma_uint32 n = 0;
    if (context.backend != ma_backend_null && ma_context_get_devices(&context, &play, &n, nullptr, nullptr) == MA_SUCCESS)
        for (ma_uint32 i = 0; i < n; i++)
            out.push_back({ idText(play[i].id), play[i].name });
    ma_context_uninit(&context);
    return out;
}

bool AudioOutput::open(const std::string& deviceId, std::string& error)
{
    close();
    m_device = std::make_unique<Device>();
    Device& d = *m_device;
    d.contextOk = ma_context_init(nullptr, 0, nullptr, &d.context) == MA_SUCCESS;
    if (d.contextOk && d.context.backend != ma_backend_null) {
        ma_device_config c = ma_device_config_init(ma_device_type_playback);
        c.playback.format = ma_format_f32;
        c.playback.channels = 2;
        c.sampleRate = kRate;
        c.dataCallback = &dataCallback;
        c.pUserData = this;
        c.periodSizeInMilliseconds = 20;
        ma_device_info* play = nullptr;
        ma_uint32 n = 0;
        if (!deviceId.empty() && ma_context_get_devices(&d.context, &play, &n, nullptr, nullptr) == MA_SUCCESS)
            for (ma_uint32 i = 0; i < n; i++)
                if (idText(play[i].id) == deviceId)
                    c.playback.pDeviceID = &play[i].id;
        if (ma_device_init(&d.context, &c, &d.device) == MA_SUCCESS) {
            d.deviceOk = true;
            m_deviceDelay = double(d.device.playback.internalPeriodSizeInFrames) * d.device.playback.internalPeriods /
                            std::max<ma_uint32>(1, d.device.playback.internalSampleRate);
            if (ma_device_start(&d.device) == MA_SUCCESS)
                return true;
            ma_device_uninit(&d.device);
            d.deviceOk = false;
        }
    }
    error = "No sound output: the picture is shown without sound";
    m_deviceDelay = 0.0;
    d.silent = std::thread([this, &d] {
        setThreadName("rx-nosound");
        std::vector<float> buf(kRate / 50 * 2);
        auto next = std::chrono::steady_clock::now();
        while (!d.stop) {
            render(buf.data(), buf.size() / 2);
            next += std::chrono::milliseconds(20);
            std::this_thread::sleep_until(next);
        }
    });
    return false;
}

void AudioOutput::close()
{
    m_device.reset();
    flush();
}

void AudioOutput::flush()
{
    std::lock_guard<std::mutex> lk(m_mutex);
    m_head = m_count = m_dry = 0;
    m_playing = m_timed = false;
}

void AudioOutput::write(const float* stereo, size_t frames, double pts, bool lost)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    const size_t cap = m_ring.size() / 2;
    const double jump = pts - m_endPts; // more than zero: a piece is missing
    const auto restart = [this] {
        m_head = m_count = 0;
        m_playing = false;
    };
    const bool dry = m_dry > 0;
    if (dry) {
        // The reserve ran out and silence is playing. Either this piece comes
        // too late: stop, and build a larger reserve; or it is the one after
        // a loss, in time: go on, neither the sound nor the picture waits.
        m_dry = 0;
        if (jump < -0.01) {
            m_target = std::min(kMaxTarget, std::max(m_target + 0.15, m_timed ? timeBetween(pts, m_arrival) + 0.15 : 0.0));
            restart();
        } else if (jump > kMaxHole) {
            restart();
        }
    } else if (m_count > 0 && (jump < -0.3 || jump > (lost ? kMaxHole : 0.3))) { // another programme, or a cut
        restart();
    }
    if (m_playing || m_count > 0) { // silence in the place of what is missing
        const double hole = pts - m_endPts;
        const size_t n = hole > 0.01 ? std::min(cap - m_count, size_t(hole * kRate)) : 0;
        size_t at = (m_head + m_count) % cap;
        for (size_t i = 0; i < n; i++) {
            m_ring[2 * at] = m_ring[2 * at + 1] = 0.0f;
            at = at + 1 == cap ? 0 : at + 1;
        }
        m_count += n;
        m_gaps += n > 0 && lost && !dry; // (else counted already)
    }
    if (m_count + frames > cap) { // far too late: keep the newest
        const size_t drop = std::min(m_count, m_count + frames - cap);
        m_head = (m_head + drop) % cap;
        m_count -= drop;
    }
    size_t tail = (m_head + m_count) % cap;
    for (size_t i = 0; i < frames; i++) {
        m_ring[2 * tail] = stereo[2 * i];
        m_ring[2 * tail + 1] = stereo[2 * i + 1];
        tail = tail + 1 == cap ? 0 : tail + 1;
    }
    m_count = std::min(cap, m_count + frames);
    m_endPts = pts + double(frames) / kRate;
    startIfReady();
}

void AudioOutput::startIfReady()
{
    if (m_playing || m_hold || m_count == 0)
        return;
    const double reserve = double(m_count) / kRate;
    m_playing = (m_timed ? timeBetween(m_endPts - reserve, m_arrival) : reserve) >= m_target;
}

void AudioOutput::arrival(double streamTime, double behind)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    m_timed = true;
    m_arrival = streamTime;
    if (!m_playing)
        m_target = std::clamp(behind, m_target, kMaxTarget); // never less than before
    startIfReady();
}

void AudioOutput::forgetArrival()
{
    std::lock_guard<std::mutex> lk(m_mutex);
    m_timed = false;
    startIfReady();
}

void AudioOutput::hold()
{
    std::lock_guard<std::mutex> lk(m_mutex);
    m_hold = true;
}

void AudioOutput::wantReserve(double seconds)
{
    std::lock_guard<std::mutex> lk(m_mutex);
    m_hold = false;
    if (!m_playing)
        m_target = std::clamp(seconds, m_target, kMaxTarget); // never less than before
}

double AudioOutput::buffered() const
{
    std::lock_guard<std::mutex> lk(m_mutex);
    return double(m_count) / kRate;
}

bool AudioOutput::clock(double& pts) const
{
    std::lock_guard<std::mutex> lk(m_mutex);
    if (!m_playing)
        return false;
    // between two calls of the sound card the time goes on
    const double since = std::min(0.1, std::max(0.0, steadyNow() - m_lastRender));
    pts = m_endPts - double(m_count) / kRate - m_deviceDelay + since;
    return true;
}

void AudioOutput::render(float* out, size_t frames)
{
    const float volume = m_muted ? 0.0f : m_volume.load();
    float peak = 0.0f;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_lastRender = steadyNow();
        const size_t cap = m_ring.size() / 2;
        size_t n = m_playing ? std::min(frames, m_count) : 0;
        for (size_t i = 0; i < n; i++) {
            out[2 * i] = m_ring[2 * m_head];
            out[2 * i + 1] = m_ring[2 * m_head + 1];
            m_head = m_head + 1 == cap ? 0 : m_head + 1;
        }
        m_count -= n;
        if (n < frames) {
            std::memset(out + 2 * n, 0, (frames - n) * 2 * sizeof(float));
            if (m_playing) { // ran dry: silence, and the time goes on (see write())
                m_gaps += m_dry == 0;
                m_dry += frames - n;
                m_endPts += double(frames - n) / kRate;
                if (double(m_dry) / kRate > kMaxHole) {
                    m_playing = false;
                    m_dry = 0;
                }
            }
        }
    }
    for (size_t i = 0; i < 2 * frames; i++) {
        peak = std::max(peak, std::fabs(out[i]));
        out[i] *= volume;
    }
    m_level = std::max(peak, m_level * 0.8f);
}

} // namespace sdr4atv
