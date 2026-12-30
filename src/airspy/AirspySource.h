// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../radio/RadioSource.h"

struct airspy_device;

namespace sdr4atv {

struct AirspyInfo {
    std::string serial, name; // serial: 16 hexadecimal figures
};

// Of the sample rates of a radio, the one to use: the lowest that is enough (20%
// less than wanted still is: 2.5 Msps for 3), else the highest.
uint32_t enoughRate(std::vector<uint32_t> rates, double wanted);

// Airspy R2 and Airspy Mini: 12 bits, 24 to 1750 MHz, up to 10 MHz (R2) or
// 6 MHz (Mini). config.gainDb is a step from 0 to 21 of one of the two gain
// tables of libairspy: linearity, or sensitivity with config.gain2Db = 1.
class AirspySource final : public RadioSource
{
public:
    explicit AirspySource(std::string serial) : m_serial(std::move(serial)) {}
    ~AirspySource() override { close(); }

    static const RxRadioCaps& caps();
    static std::vector<AirspyInfo> list();

    bool open(const RxRadioConfig& config, const std::atomic<bool>& abort, std::string& error) override;
    bool startRx(Samples handler, std::string& error) override;
    void stopRx() override;
    void close() override;
    double sampleRate() const override { return m_rate; }
    bool setFrequency(double hz) override;
    void setGain(double step, double sensitivity) override;
    bool streaming() const override;
    uint64_t overruns() const override { return m_lost; }

private:
    friend struct AirspyCallback;

    std::string m_serial;
    airspy_device* m_dev = nullptr;
    int m_fd = -1; // Android
    bool m_bias = false, m_rx = false;
    double m_rate = 0.0;
    Samples m_handler;
    std::atomic<uint64_t> m_lost{ 0 };
};

} // namespace sdr4atv
