// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../radio/RadioSource.h"

#include <thread>

struct fobos_dev_t;

namespace sdr4atv {

struct FobosInfo {
    std::string serial, name;
};

// RigExpert Fobos SDR: 14 bits, 50 MHz to 6 GHz, 8 to 50 MHz wide, USB 3.
// config.gainDb is the step of its variable amplifier, 0..31; config.gain2Db
// that of its preamplifier, 0..3.
class FobosSource final : public RadioSource
{
public:
    explicit FobosSource(std::string serial) : m_serial(std::move(serial)) {}
    ~FobosSource() override { close(); }

    static const RxRadioCaps& caps();
    static std::vector<FobosInfo> list();

    bool open(const RxRadioConfig& config, const std::atomic<bool>& abort, std::string& error) override;
    bool startRx(Samples handler, std::string& error) override;
    void stopRx() override;
    void close() override;
    double sampleRate() const override { return m_rate; }
    bool setFrequency(double hz) override;
    void setGain(double vga, double lna) override;
    bool streaming() const override { return m_streaming; }
    uint64_t overruns() const override { return m_lost; }

private:
    static void callback(float* samples, uint32_t count, void* context);

    std::string m_serial;
    fobos_dev_t* m_dev = nullptr;
    int m_fd = -1; // Android
    double m_rate = 0.0;
    Samples m_handler;
    std::thread m_thread;
    std::atomic<bool> m_streaming{ false };
    std::atomic<uint64_t> m_lost{ 0 };
};

} // namespace sdr4atv
