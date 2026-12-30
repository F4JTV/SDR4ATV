// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../radio/RadioSink.h"

#include <memory>
#include <mutex>
#include <thread>

namespace sdr4atv {

class BladeRfDevice;

// Nuand bladeRF, output TX (x40, x115: 300 MHz to 3.8 GHz) or TX1 (2.0 micro:
// 47 MHz to 6 GHz). The gain is that of libbladeRF: 60 dB is about 0 dBm.
class BladeRfSink final : public RadioSink
{
public:
    static constexpr double kMaxGainDb = 66.0;

    explicit BladeRfSink(std::string serial) : m_serial(std::move(serial)) {}
    ~BladeRfSink() override;

    size_t bytesPerSample() const override { return 4; }
    double fullScale() const override { return 2047.0; } // 12 bits

    bool open(const RadioConfig& config, const std::atomic<bool>& abort, std::string& error) override;
    bool startTx(IqRing* ring, std::string& error) override;
    void stopTx() override;
    void close() override;
    void setGain(double db) override;
    bool streaming() const override { return m_streaming; }
    uint64_t underruns() const override { return m_underruns; }
    std::string notice() const override;

private:
    void run();
    void tell(const std::string& text);

    std::string m_serial;
    std::shared_ptr<BladeRfDevice> m_device;
    double m_rate = 0.0;
    std::atomic<double> m_gain{ 0.0 };
    IqRing* m_ring = nullptr;
    std::thread m_thread;
    std::atomic<bool> m_stop{ false }, m_streaming{ false }, m_live{ false };
    std::atomic<uint64_t> m_underruns{ 0 };
    mutable std::mutex m_mutex;
    std::string m_notice;
};

} // namespace sdr4atv
