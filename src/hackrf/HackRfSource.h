// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../radio/RadioSource.h"
#include "HackRfCommon.h"

#include <mutex>

namespace sdr4atv {

class HackRfSource final : public RadioSource
{
public:
    explicit HackRfSource(std::string serial) : m_serial(std::move(serial)) {}
    ~HackRfSource() override { close(); }

    static const RxRadioCaps& caps();

    bool open(const RxRadioConfig& config, const std::atomic<bool>& abort, std::string& error) override;
    bool startRx(Samples handler, std::string& error) override;
    void stopRx() override;
    void close() override;
    double sampleRate() const override { return m_rate; }
    bool setFrequency(double hz) override;
    void setGain(double lna, double vga) override;
    void setAmp(bool on) override;
    bool streaming() const override;
    uint64_t overruns() const override { return 0; } // libhackrf does not report them

private:
    friend struct HackRfRxCallback;
    std::string m_serial;
    HackRfHandle m_dev;
    double m_rate = 0.0;
    Samples m_handler;
    std::vector<std::complex<float>> m_buffer;
    std::atomic<bool> m_rx{ false };
};

} // namespace sdr4atv
