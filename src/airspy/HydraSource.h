// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "AirspySource.h"

struct hydrasdr_device;

namespace sdr4atv {

// HydraSDR RFOne: 12 bits, 24 to 1800 MHz, up to 10 MHz, three antenna inputs.
// The gain works as that of the Airspy.
class HydraSource final : public RadioSource
{
public:
    // input: 0 = ANT, 1 = CABLE1, 2 = CABLE2
    HydraSource(std::string serial, int input) : m_serial(std::move(serial)), m_input(input) {}
    ~HydraSource() override { close(); }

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
    friend struct HydraCallback;

    std::string m_serial;
    int m_input;
    hydrasdr_device* m_dev = nullptr;
    int m_fd = -1; // Android
    bool m_bias = false, m_rx = false;
    double m_rate = 0.0;
    Samples m_handler;
    std::atomic<uint64_t> m_lost{ 0 };
};

} // namespace sdr4atv
