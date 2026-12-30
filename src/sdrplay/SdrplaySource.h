// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../radio/RadioSource.h"
#include "SdrplayApi.h"

#include <mutex>

namespace sdr4atv {

struct SdrplayInfo {
    std::string serial, name; // name: "RSP1A", "RSPdx"...
};

// SDRplay RSP1, RSP1A, RSP1B, RSP2, RSPduo (one of its tuners), RSPdx and
// RSPdx-R2: 14 bits, up to 2 GHz, up to 10 MHz. config.gainDb is the gain of the
// intermediate frequency, 0..39 dB, which config.agc adjusts by itself;
// config.gain2Db that of the preamplifier, 0..9 steps.
class SdrplaySource final : public RadioSource
{
public:
    // input: 0 = A or tuner 1, 1 = B or tuner 2, 2 = C (the RSP1 have only one)
    // notches: filters against the FM and DAB broadcasters
    SdrplaySource(std::string serial, int input, bool notches)
        : m_serial(std::move(serial)), m_input(input), m_notches(notches) {}
    ~SdrplaySource() override { close(); }

    static const RxRadioCaps& caps();
    static std::vector<SdrplayInfo> list();

    bool open(const RxRadioConfig& config, const std::atomic<bool>& abort, std::string& error) override;
    bool startRx(Samples handler, std::string& error) override;
    void stopRx() override;
    void close() override;
    double sampleRate() const override { return m_rate; }
    bool setFrequency(double hz) override;
    void setGain(double ifDb, double lnaStep) override;
    void setAgc(bool on) override;
    bool streaming() const override { return m_running && !m_removed; }
    uint64_t overruns() const override { return m_lost; }
    std::string notice() const override;

private:
    static void onSamples(short* i, short* q, RspStreamInfo* info, unsigned count, unsigned reset, void* context);
    static void onEvent(int event, int tuner, RspEventParams* params, void* context);
    void gainToParams();
    bool update(unsigned reasons);

    std::string m_serial;
    int m_input;
    bool m_notches;
    const SdrplayApi* m_api = nullptr;
    RspDevice m_device{};
    RspChannelParams* m_channel = nullptr;
    std::mutex m_mutex; // the settings
    double m_rate = 0.0, m_lnaStep = 0.0;
    std::atomic<bool> m_running{ false }, m_removed{ false }, m_overload{ false };
    Samples m_handler;
    std::vector<std::complex<float>> m_block;
    // to notice the samples that are missing between two blocks
    unsigned m_first = 0, m_lastCount = 0, m_step = 0;
    std::atomic<uint64_t> m_lost{ 0 };
};

} // namespace sdr4atv
