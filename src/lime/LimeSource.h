// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../radio/RadioSource.h"

#include <memory>
#include <mutex>
#include <thread>

namespace sdr4atv {

class LimeDevice;

class LimeSource final : public RadioSource
{
public:
    LimeSource(std::string serial, int antenna) : m_serial(std::move(serial)), m_antenna(antenna) {}
    ~LimeSource() override;

    static const RxRadioCaps& caps();

    bool open(const RxRadioConfig& config, const std::atomic<bool>& abort, std::string& error) override;
    bool startRx(Samples handler, std::string& error) override;
    void stopRx() override;
    void close() override;
    double sampleRate() const override;
    bool setFrequency(double hz) override;
    void setGain(double db, double) override;
    bool streaming() const override { return m_streaming; }
    uint64_t overruns() const override { return m_overruns; }
    std::string notice() const override;

private:
    void run();

    std::string m_serial;
    int m_antenna;
    std::shared_ptr<LimeDevice> m_device;
    Samples m_handler;
    std::thread m_thread;
    std::atomic<bool> m_stop{ false }, m_streaming{ false };
    std::atomic<uint64_t> m_overruns{ 0 };
    mutable std::mutex m_mutex;
    std::string m_notice;
};

} // namespace sdr4atv
