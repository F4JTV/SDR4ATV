// SPDX-License-Identifier: GPL-3.0-or-later
//
// What the HackRF transmitter and receiver share: library start-up, device
// list, and which devices SDR4ATV itself already uses. (A HackRF is half duplex:
// receiving and transmitting at the same time takes two of them.)
#pragma once

#include <atomic>
#include <string>
#include <vector>

struct hackrf_device;

namespace sdr4atv {

struct HackRfDeviceInfo {
    std::string serial;
    std::string board;
};

std::vector<HackRfDeviceInfo> listHackRfs(std::string* error = nullptr);

std::string hackRfError(const char* what, int code);

// One open device, released by close() or the destructor.
class HackRfHandle
{
public:
    ~HackRfHandle() { close(); }
    // Empty serial number: the first device that SDR4ATV does not use yet
    // (abort: ends the wait for the permission, on Android)
    bool open(const std::string& serial, const std::atomic<bool>& abort, std::string& error);
    void close();
    hackrf_device* get() const { return m_dev; }
    explicit operator bool() const { return m_dev != nullptr; }

private:
    hackrf_device* m_dev = nullptr;
    std::string m_used;
    int m_fd = -1; // Android
};

} // namespace sdr4atv
