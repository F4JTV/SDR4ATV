// SPDX-License-Identifier: GPL-3.0-or-later
//
// ADALM-Pluto and Pluto+ receiver, over USB or over the network. It can run
// while the same device transmits (PlutoSink): see PlutoDevice.
#pragma once

#include "../radio/RadioSource.h"
#include "PlutoTarget.h"

#include <memory>
#include <mutex>
#include <thread>

namespace sdr4atv {

class IioClient;
class PlutoDevice;

class PlutoSource final : public RadioSource
{
public:
    explicit PlutoSource(PlutoTarget target);
    ~PlutoSource() override;

    static const RxRadioCaps& caps(bool network);

    bool open(const RxRadioConfig& config, const std::atomic<bool>& abort, std::string& error) override;
    bool startRx(Samples handler, std::string& error) override;
    void stopRx() override;
    void close() override;
    double sampleRate() const override;
    bool setFrequency(double hz) override;
    void setGain(double db, double) override;
    void setAgc(bool on) override;
    bool streaming() const override { return m_streaming; }
    uint64_t overruns() const override { return m_overruns; }
    std::string notice() const override;

private:
    bool configure(const RxRadioConfig& config, std::string& error);
    void streamThread();
    void controlThread();

    PlutoTarget m_target;
    std::shared_ptr<PlutoDevice> m_device;
    std::unique_ptr<IioClient> m_stream;
    size_t m_bufferSamples = 0;
    Samples m_handler;
    std::thread m_streamThread, m_controlThread;
    std::atomic<bool> m_stop{ false }, m_streaming{ false };
    std::atomic<double> m_gain{ 30.0 }, m_frequency{ 0.0 };
    std::atomic<bool> m_agc{ false }, m_changed{ false };
    std::atomic<uint64_t> m_overruns{ 0 };
    mutable std::mutex m_mutex;
    std::string m_notice;
};

} // namespace sdr4atv
