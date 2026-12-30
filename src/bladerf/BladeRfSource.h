// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../radio/RadioSource.h"

#include <memory>
#include <mutex>
#include <thread>

namespace sdr4atv {

class BladeRfDevice;

// Nuand bladeRF (x40, x115: 300 MHz to 3.8 GHz) and bladeRF 2.0 micro (70 MHz
// to 6 GHz), input RX or RX1: 12 bits, USB 3. config.gainDb is the whole gain,
// 0..60 dB.
class BladeRfSource final : public RadioSource
{
public:
    explicit BladeRfSource(std::string serial) : m_serial(std::move(serial)) {}
    ~BladeRfSource() override;

    static const RxRadioCaps& caps();

    bool open(const RxRadioConfig& config, const std::atomic<bool>& abort, std::string& error) override;
    bool startRx(Samples handler, std::string& error) override;
    void stopRx() override;
    void close() override;
    double sampleRate() const override;
    bool setFrequency(double hz) override;
    void setGain(double db, double) override;
    void setAgc(bool on) override;
    bool streaming() const override { return m_streaming; }
    uint64_t overruns() const override { return m_lost; }
    std::string notice() const override;

private:
    void receive();

    std::string m_serial;
    std::shared_ptr<BladeRfDevice> m_device;
    double m_gain = 0.0;
    bool m_bias = false;
    std::mutex m_mutex; // the gain
    std::atomic<bool> m_agc{ false }, m_noAgc{ false };
    Samples m_handler;
    std::thread m_thread;
    std::atomic<bool> m_stop{ false }, m_streaming{ false };
    std::atomic<uint64_t> m_lost{ 0 };
};

} // namespace sdr4atv
