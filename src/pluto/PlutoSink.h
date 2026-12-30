// SPDX-License-Identifier: GPL-3.0-or-later
//
// ADALM-Pluto and Pluto+ transmitter, over USB or over the network, through
// the IIO server that runs in the device (its standard firmware).
#pragma once

#include "../radio/RadioSink.h"
#include "PlutoTarget.h"

#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace sdr4atv {

class IioClient;
class PlutoDevice;

class PlutoSink final : public RadioSink
{
public:
    explicit PlutoSink(PlutoTarget target);
    ~PlutoSink() override;

    static constexpr double kMinGainDb = -89.75; // muted, for all practical purposes
    static constexpr double kMaxGainDb = 0.0;

    size_t bytesPerSample() const override { return 4; }
    double fullScale() const override { return 32767.0; }

    bool open(const RadioConfig& config, const std::atomic<bool>& abort, std::string& error) override;
    bool startTx(IqRing* ring, std::string& error) override;
    void stopTx() override;
    void close() override;
    void setGain(double db) override { m_gain = db; }
    bool streaming() const override { return m_streaming; }
    uint64_t underruns() const override { return m_underruns; }
    std::string notice() const override;

private:
    bool configure(const RadioConfig& config, std::string& error);
    bool applyGain(double db, std::string& error);
    void streamThread();
    void controlThread();
    void setNotice(const std::string& text);

    PlutoTarget m_target;
    std::shared_ptr<PlutoDevice> m_device;
    std::unique_ptr<IioClient> m_stream; // samples only
    double m_rate = 0.0;
    size_t m_bufferSamples = 0;

    IqRing* m_ring = nullptr;
    std::thread m_streamThread, m_controlThread;
    std::atomic<double> m_gain{ kMinGainDb };
    std::atomic<bool> m_stop{ false };
    std::atomic<bool> m_streaming{ false };
    std::atomic<bool> m_flowing{ false }; // the first buffers are in the device
    std::atomic<uint64_t> m_underruns{ 0 };
    std::atomic<uint64_t> m_bytes{ 0 };
    mutable std::mutex m_mutex;
    std::condition_variable m_wake;
    bool m_muted = false, m_streamDone = false, m_controlDone = false; // m_mutex
    std::string m_notice;                                              // m_mutex
};

} // namespace sdr4atv
