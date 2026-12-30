// SPDX-License-Identifier: GPL-3.0-or-later
#include "UdpOutput.h"

#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <algorithm>

namespace sdr4atv {

namespace {
constexpr size_t kDatagram = 7 * 188;
}

bool UdpOutput::open(const std::string& hostPort, std::string& error)
{
    close();
#if defined(_WIN32)
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
    std::string text = hostPort;
    const size_t scheme = text.find("://");
    if (scheme != std::string::npos)
        text.erase(0, scheme + 3);
    if (!text.empty() && text[0] == '@')
        text.erase(0, 1);
    const size_t colon = text.rfind(':');
    std::string host = colon == std::string::npos ? text : text.substr(0, colon);
    const std::string port = colon == std::string::npos ? "1234" : text.substr(colon + 1);
    if (host.empty())
        host = "127.0.0.1";
    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_DGRAM;
    addrinfo* list = nullptr;
    if (::getaddrinfo(host.c_str(), port.c_str(), &hints, &list) != 0 || !list) {
        error = "Unknown network name: " + host;
        return false;
    }
    m_socket = (long long)::socket(list->ai_family, SOCK_DGRAM, 0);
    const auto* a = reinterpret_cast<const uint8_t*>(list->ai_addr);
    m_address.assign(a, a + list->ai_addrlen);
    ::freeaddrinfo(list);
    if (m_socket < 0) {
        error = "No network socket available";
        return false;
    }
#if defined(_WIN32)
    u_long mode = 1;
    ::ioctlsocket(SOCKET(m_socket), FIONBIO, &mode);
#else
    ::fcntl(int(m_socket), F_SETFL, ::fcntl(int(m_socket), F_GETFL, 0) | O_NONBLOCK);
#endif
    const unsigned char ttl = 1; // multicast: the local network only
    ::setsockopt(decltype(::socket(0, 0, 0))(m_socket), IPPROTO_IP, IP_MULTICAST_TTL, reinterpret_cast<const char*>(&ttl),
                 sizeof(ttl));
    m_open = true;
    return true;
}

void UdpOutput::close()
{
    if (m_socket >= 0) {
#if defined(_WIN32)
        ::closesocket(SOCKET(m_socket));
#else
        ::close(int(m_socket));
#endif
    }
    m_socket = -1;
    m_open = false;
    m_pending.clear();
}

void UdpOutput::send(const uint8_t* packets, size_t count)
{
    if (!m_open)
        return;
    m_pending.insert(m_pending.end(), packets, packets + count * 188);
    size_t at = 0;
    for (; m_pending.size() - at >= kDatagram; at += kDatagram)
        ::sendto(decltype(::socket(0, 0, 0))(m_socket), reinterpret_cast<const char*>(&m_pending[at]), kDatagram, 0,
                 reinterpret_cast<const sockaddr*>(m_address.data()), socklen_t(m_address.size()));
    m_pending.erase(m_pending.begin(), m_pending.begin() + long(at));
}

} // namespace sdr4atv
