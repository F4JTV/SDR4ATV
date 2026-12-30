// SPDX-License-Identifier: GPL-3.0-or-later
//
// A bladeRF that SDR4ATV has opened, shared by its transmitter and its receiver:
// both can run at the same time. The 2.0 micro then has one sample rate for
// both, which belongs to the transmitter while it is on; the first ones (x40,
// x115) have one for each.
#pragma once

#include "BladeRfApi.h"

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace sdr4atv {

struct BladeRfInfo {
    std::string serial, name;
};

class BladeRfDevice
{
public:
    ~BladeRfDevice();
    static std::vector<BladeRfInfo> list();
    // Empty serial number: first device found. Opens it, or returns the
    // device that is already open.
    static std::shared_ptr<BladeRfDevice> acquire(const std::string& serial, std::string& error);

    const BladeRfApi& api() const { return *m_api; }
    bladerf* handle() const { return m_dev; }

    // One rate for both directions
    bool oneRate() const { return m_oneRate; }
    double sampleRate(bool tx) const { return m_rate[m_oneRate ? 0 : int(tx)]; }
    // The receiver of a 2.0 micro that transmits keeps the rate that it finds
    bool setSampleRate(bool tx, double rate, std::string& error);
    void setBandwidth(bool tx, double hz);
    // false: this bladeRF does not go there
    bool setFrequency(bool tx, double hz);
    // Within the range of the bladeRF
    void setGain(bool tx, double db);

    // Blocks of about 5 ms, a multiple of 1024 samples
    unsigned blockSamples(bool tx) const;
    int configure(bool tx); // the stream; needed before each start

    // Receiver: runs between these two. Its user holds 'receiving' during each
    // exchange, because a new sample rate stops it for a moment;
    // 'receiverStarts' counts the starts.
    bool startReceiver(std::string& error);
    void stopReceiver();
    std::mutex receiving;
    std::atomic<bool> pauseWanted{ false }; // the receiver must not take it again
    std::atomic<unsigned> receiverStarts{ 0 };

    std::atomic<bool> transmitting{ false };

private:
    BladeRfDevice() = default;

    const BladeRfApi* m_api = nullptr;
    bladerf* m_dev = nullptr;
    std::string m_serial;
    bool m_oneRate = true;
    bool m_receiverOn = false; // 'receiving' held
    std::mutex m_mutex;        // settings
    std::atomic<double> m_rate[2] = { 0.0, 0.0 };
};

} // namespace sdr4atv
