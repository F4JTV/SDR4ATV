// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../radio/RadioSink.h"
#include "HackRfCommon.h"

#include <atomic>
#include <cstdint>
#include <string>

namespace sdr4atv {

class IqRing;

class HackRfSink final : public RadioSink
{
public:
    // Empty serial number: first device found
    explicit HackRfSink(std::string serial);
    ~HackRfSink() override;

    bool open(const RadioConfig& config, const std::atomic<bool>& abort, std::string& error) override;
    void close() override;

    void setGain(double db) override;
    void setAmp(bool on) override;

    bool startTx(IqRing* ring, std::string& error) override;
    void stopTx() override;
    bool streaming() const override;

    uint64_t underruns() const override { return m_underruns.load(); }

private:
    friend struct HackRfCallbacks;

    bool configure(const RadioConfig& config, std::string& error);

    std::string m_serial;
    HackRfHandle m_dev;
    IqRing* m_ring = nullptr;
    std::atomic<uint64_t> m_underruns{ 0 };
    std::atomic<bool> m_tx{ false };
};

} // namespace sdr4atv
