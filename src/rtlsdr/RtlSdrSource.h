// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../radio/RadioSource.h"

#include <thread>

struct rtlsdr_dev;

namespace sdr4atv {

struct RtlSdrInfo {
    std::string serial, name;
};

// RTL-SDR receivers (RTL2832U with an R820T/R828D... tuner), 8 bits, up to
// about 2.4 MHz: the narrow DATV modes.
class RtlSdrSource final : public RadioSource
{
public:
    explicit RtlSdrSource(std::string serial) : m_serial(std::move(serial)) {}
    ~RtlSdrSource() override { close(); }

    static const RxRadioCaps& caps();
    static std::vector<RtlSdrInfo> list();

    bool open(const RxRadioConfig& config, const std::atomic<bool>& abort, std::string& error) override;
    bool startRx(Samples handler, std::string& error) override;
    void stopRx() override;
    void close() override;
    double sampleRate() const override { return m_rate; }
    bool setFrequency(double hz) override;
    void setGain(double db, double) override;
    void setAgc(bool on) override;
    bool streaming() const override { return m_streaming; }
    uint64_t overruns() const override { return 0; }

private:
    static void callback(unsigned char* buf, uint32_t len, void* ctx);

    std::string m_serial;
    rtlsdr_dev* m_dev = nullptr;
    int m_fd = -1; // Android
    bool m_agc = false, m_bias = false;
    double m_gain = 0.0;
    std::vector<int> m_gains; // tenths of dB
    double m_rate = 0.0;
    Samples m_handler;
    std::vector<std::complex<float>> m_buffer;
    std::thread m_thread;
    std::atomic<bool> m_streaming{ false };
};

} // namespace sdr4atv
