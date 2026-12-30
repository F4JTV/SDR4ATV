// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../radio/RadioSink.h"

#include <memory>
#include <mutex>
#include <thread>

namespace sdr4atv {

class LimeDevice;

class LimeSink final : public RadioSink
{
public:
    explicit LimeSink(std::string serial) : m_serial(std::move(serial)) {}
    ~LimeSink() override;

    size_t bytesPerSample() const override { return 4; }
    double fullScale() const override { return 32767.0; }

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

    std::string m_serial;
    std::shared_ptr<LimeDevice> m_device;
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
