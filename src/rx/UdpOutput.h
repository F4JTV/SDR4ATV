// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace sdr4atv {

// Sends transport stream packets over UDP, seven per datagram (VLC:
// udp://@:1234). Does not block.
class UdpOutput
{
public:
    ~UdpOutput() { close(); }
    bool open(const std::string& hostPort, std::string& error);
    void close();
    bool isOpen() const { return m_open; }
    void send(const uint8_t* packets, size_t count);

private:
    bool m_open = false;
    long long m_socket = -1;
    std::vector<uint8_t> m_address;
    std::vector<uint8_t> m_pending;
};

} // namespace sdr4atv
