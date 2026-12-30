// SPDX-License-Identifier: GPL-3.0-or-later
//
// A Pluto or Pluto+ that SDR4ATV is connected to, shared by its transmitter
// (PlutoSink) and its receiver (PlutoSource): both can run at the same time.
// They share the sample rate, which belongs to the transmitter while it is on.
#pragma once

#include "IioClient.h"
#include "PlutoTarget.h"

#include <atomic>
#include <memory>
#include <string>
#include <vector>

namespace sdr4atv {

struct PlutoInfo {
    std::string model;    // "Analog Devices PlutoSDR Rev.C (Z7010-AD9363A)"
    std::string serial;
    std::string firmware;
    double minHz = 0.0, maxHz = 0.0; // transmit frequencies
};

struct PlutoUsbInfo {
    std::string serial, product;
    bool accessible = false;
};

constexpr const char* kPlutoDac = "cf-ad9361-dds-core-lpc";
constexpr const char* kPlutoAdc = "cf-ad9361-lpc";

class PlutoDevice
{
public:
    static std::vector<PlutoUsbInfo> listUsb();
    // Connects, or returns the connection that is already open
    static std::shared_ptr<PlutoDevice> acquire(const PlutoTarget& target, const std::atomic<bool>& abort,
                                                std::string& error);
    // Reads what the device says about itself. Blocks (up to a few seconds
    // when nothing answers).
    static bool probe(const PlutoTarget& target, PlutoInfo& info, const std::atomic<bool>& abort,
                      std::string& error);

    // Attributes. Samples travel on separate connections (openStream), so that
    // the levels can change while the samples of a buffer are on their way.
    IioClient& control() { return *m_control; }
    std::unique_ptr<IioClient> openStream(const std::atomic<bool>& abort, std::string& error);
    const IioContext& context() const { return m_context; }
    const IioDevice* phy() const;
    const IioChannel* lo(bool tx) const;
    void frequencyRange(bool tx, double& minHz, double& maxHz);

    // Of both directions
    bool setSampleRate(long rate, std::string& error);
    double sampleRate() const { return m_rate; }

    std::atomic<bool> transmitting{ false };

    // Text of a value for the device, whatever the locale (0 or 6 decimals)
    static std::string number(double v, int decimals);
    static std::string megahertz(double hz);

private:
    PlutoDevice() = default;
    bool matches(const PlutoTarget& t) const;
    bool enableFilter(bool on, std::string& error);
    bool filterEnabled() const;

    PlutoTarget m_target;
    std::shared_ptr<IioUsbDevice> m_usb;
    std::unique_ptr<IioClient> m_control;
    IioContext m_context;
    std::atomic<double> m_rate{ 0.0 };
};

} // namespace sdr4atv
