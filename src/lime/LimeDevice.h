// SPDX-License-Identifier: GPL-3.0-or-later
//
// A LimeSDR (USB, Mini, Mini 2.x) that SDR4ATV has opened, shared by its
// transmitter and its receiver: both can run at the same time, at the same
// sample rate, which belongs to the transmitter while it is on.
#pragma once

#include "LimeApi.h"

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace sdr4atv {

struct LimeInfo {
    std::string serial, name; // "LimeSDR Mini"
};

class LimeDevice
{
public:
    ~LimeDevice();
    static std::vector<LimeInfo> list();
    // Empty serial number: first device found. Opens it, or returns the
    // device that is already open.
    // (abort: ends the wait for the permission, on Android)
    static std::shared_ptr<LimeDevice> acquire(const std::string& serial, const std::atomic<bool>& abort,
                                               std::string& error);

    const LimeApi& api() const { return *m_api; }
    void* handle() const { return m_dev; }

    // Enables one direction (channel 1) and tunes it
    struct Path {
        double frequencyHz = 0.0;
        double sampleRate = 0.0; // 0: as it is
        double filterHz = 0.0;
        unsigned gainDb = 0;
        int antenna = 255; // LMS_PATH_*, 255 = automatic
    };
    bool enable(bool tx, const Path& p, std::string& error);
    void disable(bool tx);
    void frequencyRange(bool tx, double& minHz, double& maxHz) const;
    bool setFrequency(bool tx, double hz);
    void setGain(bool tx, unsigned db);
    bool calibrate(bool tx, double bandwidthHz);
    double sampleRate() const { return m_rate; }

    // The receive stream is paused while the sample rate changes: its user
    // holds this mutex during each exchange.
    std::mutex receiving;
    std::atomic<bool> pauseWanted{ false }; // the receiver must not take it again
    void setReceiveStream(LmsStream* s);

    std::atomic<bool> transmitting{ false };
    std::string errorText(const char* what) const;

private:
    LimeDevice() = default;
    bool setSampleRate(double rate, std::string& error);

    const LimeApi* m_api = nullptr;
    void* m_dev = nullptr;
    std::string m_serial, m_name;
    int m_fd = -1; // Android
    LmsStream* m_rxStream = nullptr; // 'receiving' held
    std::mutex m_mutex;              // settings
    std::atomic<double> m_rate{ 0.0 };
};

} // namespace sdr4atv
