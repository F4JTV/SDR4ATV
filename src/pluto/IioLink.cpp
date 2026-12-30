// SPDX-License-Identifier: GPL-3.0-or-later
#include "IioLink.h"

#if defined(_WIN32)
#include <winsock2.h> // before any <windows.h>
#include <ws2tcpip.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <libusb.h>

#if defined(__ANDROID__)
#include "../platform/AndroidPlatform.h"
#endif

#include <algorithm>
#include <chrono>
#include <cstring>

namespace sdr4atv {

// ---------------------------------------------------------------- buffering

bool IioLink::fill(size_t wanted, std::string& error)
{
    constexpr size_t kCapacity = 65536;
    if (m_buffer.empty())
        m_buffer.resize(kCapacity);
    m_begin = m_end = 0;
    const size_t got = receive(m_buffer.data(), wanted, m_buffer.size(), error);
    m_end = got;
    return got > 0;
}

bool IioLink::read(void* data, size_t n, std::string& error)
{
    uint8_t* out = static_cast<uint8_t*>(data);
    while (n > 0) {
        if (m_begin == m_end && !fill(n, error))
            return false;
        const size_t chunk = std::min(n, m_end - m_begin);
        std::memcpy(out, m_buffer.data() + m_begin, chunk);
        m_begin += chunk;
        out += chunk;
        n -= chunk;
    }
    return true;
}

bool IioLink::readLine(std::string& line, std::string& error)
{
    line.clear();
    for (;;) {
        if (m_begin == m_end && !fill(1, error))
            return false;
        const char c = char(m_buffer[m_begin++]);
        if (c == '\n' || c == '\r') {
            if (!line.empty())
                return true;
            continue; // empty line before the answer
        }
        if (line.size() > 4096) {
            error = "Unexpected answer from the device";
            return false;
        }
        line += c;
    }
}

// ---------------------------------------------------------------------- TCP

namespace {

#if defined(_WIN32)
using Socket = SOCKET;
constexpr Socket kNoSocket = INVALID_SOCKET;
void closeSocket(Socket s) { ::closesocket(s); }
void shutdownSocket(Socket s) { ::shutdown(s, SD_BOTH); }
bool setBlocking(Socket s, bool on)
{
    u_long mode = on ? 0 : 1;
    return ::ioctlsocket(s, FIONBIO, &mode) == 0;
}
bool connecting() { return WSAGetLastError() == WSAEWOULDBLOCK; }
bool interrupted() { return WSAGetLastError() == WSAEINTR; }
bool timedOut() { return WSAGetLastError() == WSAETIMEDOUT; }
int pollSocket(pollfd* p, int ms) { return ::WSAPoll(p, 1, ms); }
constexpr int kSendFlags = 0;
struct WinsockStart {
    WinsockStart()
    {
        WSADATA d;
        WSAStartup(MAKEWORD(2, 2), &d);
    }
};
#else
using Socket = int;
constexpr Socket kNoSocket = -1;
void closeSocket(Socket s) { ::close(s); }
void shutdownSocket(Socket s) { ::shutdown(s, SHUT_RDWR); }
bool setBlocking(Socket s, bool on)
{
    const int f = ::fcntl(s, F_GETFL, 0);
    return f >= 0 && ::fcntl(s, F_SETFL, on ? (f & ~O_NONBLOCK) : (f | O_NONBLOCK)) == 0;
}
bool connecting() { return errno == EINPROGRESS; }
bool interrupted() { return errno == EINTR; }
bool timedOut() { return errno == EAGAIN || errno == EWOULDBLOCK; }
int pollSocket(pollfd* p, int ms) { return ::poll(p, 1, ms); }
#if defined(MSG_NOSIGNAL)
constexpr int kSendFlags = MSG_NOSIGNAL; // a closed connection is an error, not a signal
#else
constexpr int kSendFlags = 0;
#endif
#endif

constexpr int kConnectTimeoutMs = 4000;
constexpr int kIoTimeoutMs = 5000;

class TcpLink : public IioLink
{
public:
    explicit TcpLink(Socket s) : m_socket(s) {}
    ~TcpLink() override { closeSocket(m_socket); }

    bool write(const void* data, size_t n, std::string& error) override
    {
        const char* p = static_cast<const char*>(data);
        while (n > 0) {
            const auto r = ::send(m_socket, p, int(std::min<size_t>(n, 1 << 20)), kSendFlags);
            if (r < 0 && interrupted())
                continue;
            if (r <= 0) {
                error = timedOut() ? "The device does not take data any more" : "Connection to the device lost";
                return false;
            }
            p += r;
            n -= size_t(r);
        }
        return true;
    }

    void abort() override { shutdownSocket(m_socket); }

protected:
    size_t receive(uint8_t* buffer, size_t, size_t capacity, std::string& error) override
    {
        for (;;) {
            const auto r = ::recv(m_socket, reinterpret_cast<char*>(buffer), int(capacity), 0);
            if (r > 0)
                return size_t(r);
            if (r < 0 && interrupted())
                continue;
            error = r < 0 && timedOut() ? "The device does not answer" : "Connection to the device lost";
            return 0;
        }
    }

private:
    Socket m_socket;
};

} // namespace

std::unique_ptr<IioLink> connectIioTcp(const std::string& address, const std::atomic<bool>& abort,
                                       std::string& error)
{
#if defined(_WIN32)
    static const WinsockStart winsock;
#endif
    std::string host = address, port = "30431";
    // "host:port", but not a bare IPv6 address
    const size_t colon = host.rfind(':');
    if (colon != std::string::npos && host.find(':') == colon) {
        port = host.substr(colon + 1);
        host.resize(colon);
    }
    if (host.empty()) {
        error = "Enter the network address of the Pluto";
        return nullptr;
    }
    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* list = nullptr;
    if (::getaddrinfo(host.c_str(), port.c_str(), &hints, &list) != 0 || !list) {
        error = "Unknown network name: " + host + " (use the IP address of the Pluto)";
        return nullptr;
    }
    Socket s = kNoSocket;
    for (addrinfo* a = list; a && s == kNoSocket && !abort; a = a->ai_next) {
        s = ::socket(a->ai_family, a->ai_socktype, a->ai_protocol);
        if (s == kNoSocket)
            continue;
        setBlocking(s, false);
        bool ok = ::connect(s, a->ai_addr, int(a->ai_addrlen)) == 0;
        if (!ok && connecting()) {
            for (int waited = 0; waited < kConnectTimeoutMs && !abort; waited += 50) {
                pollfd p{};
                p.fd = s;
                p.events = POLLOUT;
                if (pollSocket(&p, 50) > 0) {
                    int e = 0;
                    socklen_t len = sizeof(e);
                    ::getsockopt(s, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&e), &len);
                    ok = e == 0 && !(p.revents & (POLLERR | POLLHUP));
                    break;
                }
            }
        }
        if (!ok) {
            closeSocket(s);
            s = kNoSocket;
        }
    }
    ::freeaddrinfo(list);
    if (s == kNoSocket) {
        error = "No Pluto answers at " + host + ": check the address, the cable and the network";
        return nullptr;
    }
    setBlocking(s, true);
    const int one = 1;
    ::setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&one), sizeof(one));
    const int size = 2 << 20;
    ::setsockopt(s, SOL_SOCKET, SO_SNDBUF, reinterpret_cast<const char*>(&size), sizeof(size));
#if defined(_WIN32)
    const DWORD timeout = kIoTimeoutMs;
#else
    timeval timeout{};
    timeout.tv_sec = kIoTimeoutMs / 1000;
#endif
    ::setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
    ::setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
    return std::make_unique<TcpLink>(s);
}

// ---------------------------------------------------------------------- USB

namespace {

// Vendor requests of the IIO interface (iiod, FunctionFS)
constexpr uint8_t kResetPipes = 0;
constexpr uint8_t kOpenPipe = 1;
constexpr uint8_t kClosePipe = 2;
constexpr unsigned kUsbTimeoutMs = 5000;

bool isPluto(const libusb_device_descriptor& d)
{
    return (d.idVendor == 0x0456 && d.idProduct == 0xb673) || (d.idVendor == 0x2fa2 && d.idProduct == 0x5a32);
}

std::string usbString(libusb_device_handle* h, uint8_t index)
{
    unsigned char text[128];
    if (index == 0)
        return {};
    const int n = libusb_get_string_descriptor_ascii(h, index, text, sizeof(text));
    return n > 0 ? std::string(reinterpret_cast<char*>(text), size_t(n)) : std::string();
}

std::string usbError(const char* what, int code)
{
    return std::string(what) + ": " + libusb_error_name(code);
}

} // namespace

namespace {

std::string transferError(int code)
{
    switch (code) {
    case LIBUSB_ERROR_NO_DEVICE:
    case LIBUSB_ERROR_IO:
    case LIBUSB_ERROR_PIPE:
        return "USB connection lost";
    case LIBUSB_ERROR_TIMEOUT:
        return "The device does not answer";
    default:
        return usbError("USB", code);
    }
}

} // namespace

class UsbPipe : public IioLink
{
public:
    UsbPipe(std::shared_ptr<IioUsbDevice> d, size_t index) : m_device(std::move(d)), m_index(index) {}
    ~UsbPipe() override
    {
        m_device->control(kClosePipe, uint16_t(m_index));
        m_device->m_endpoints[m_index].used = false;
    }

    bool write(const void* data, size_t n, std::string& error) override
    {
        unsigned char* p = const_cast<unsigned char*>(static_cast<const unsigned char*>(data));
        while (n > 0) {
            int sent = 0;
            const int r = m_abort ? int(LIBUSB_ERROR_INTERRUPTED)
                                  : libusb_bulk_transfer(m_device->m_handle, m_device->m_endpoints[m_index].out, p,
                                                         int(std::min<size_t>(n, 1 << 20)), &sent, kUsbTimeoutMs);
            if (r != LIBUSB_SUCCESS) {
                error = transferError(r);
                return false;
            }
            p += sent;
            n -= size_t(sent);
        }
        return true;
    }

    void abort() override { m_abort = true; }

protected:
    size_t receive(uint8_t* buffer, size_t wanted, size_t capacity, std::string& error) override
    {
        // Whole packets (512 bytes) only: a transfer ends with a short packet,
        // or when everything asked for has arrived.
        const size_t size = std::min(capacity, (wanted + 511) / 512 * 512);
        for (;;) {
            int got = 0;
            const int r = m_abort ? int(LIBUSB_ERROR_INTERRUPTED)
                                  : libusb_bulk_transfer(m_device->m_handle, m_device->m_endpoints[m_index].in,
                                                         buffer, int(size), &got, kUsbTimeoutMs);
            if (r != LIBUSB_SUCCESS) {
                error = transferError(r);
                return 0;
            }
            if (got > 0) // otherwise an empty packet
                return size_t(got);
        }
    }

private:
    std::shared_ptr<IioUsbDevice> m_device;
    size_t m_index;
    std::atomic<bool> m_abort{ false };
};

std::vector<IioUsbInfo> IioUsbDevice::list()
{
    std::vector<IioUsbInfo> out;
#if defined(__ANDROID__)
    for (const auto& a : android::listUsbRadios(android::UsbRadio::Pluto)) {
        IioUsbInfo i;
        i.product = a.product;
        i.accessible = true;
        out.push_back(i);
    }
    return out;
#else
    libusb_context* context = nullptr;
    if (libusb_init(&context) != LIBUSB_SUCCESS)
        return out;
    libusb_device** devices = nullptr;
    const long long count = libusb_get_device_list(context, &devices);
    for (long long i = 0; i < count; i++) {
        libusb_device_descriptor d;
        if (libusb_get_device_descriptor(devices[i], &d) != LIBUSB_SUCCESS || !isPluto(d))
            continue;
        IioUsbInfo info;
        libusb_device_handle* h = nullptr;
        const int r = libusb_open(devices[i], &h);
        if (r == LIBUSB_ERROR_NOT_SUPPORTED)
            continue; // Windows lists some devices twice, one of them unusable
        if (r == LIBUSB_SUCCESS) {
            info.serial = usbString(h, d.iSerialNumber);
            info.product = usbString(h, d.iProduct);
            info.accessible = true;
            libusb_close(h);
        }
        if (info.product.empty())
            info.product = "PlutoSDR";
        out.push_back(info);
    }
    if (devices)
        libusb_free_device_list(devices, 1);
    libusb_exit(context);
    return out;
#endif
}

std::shared_ptr<IioUsbDevice> IioUsbDevice::open(const std::string& serial, const std::atomic<bool>& abort,
                                                 std::string& error)
{
    std::shared_ptr<IioUsbDevice> dev(new IioUsbDevice);
#if defined(__ANDROID__)
    (void)serial;
    const int fd = android::openUsbRadio(android::UsbRadio::Pluto, abort);
    if (fd < 0) {
        error = fd == android::NoAnswer || fd == android::RadioRefused
                    ? "Allow SDR4ATV to use the Pluto in the Android dialog, then try again"
                    : "No Pluto found: plug it in with a USB OTG adapter";
        return nullptr;
    }
    dev->m_androidFd = fd;
    libusb_set_option(nullptr, LIBUSB_OPTION_NO_DEVICE_DISCOVERY);
    int r = libusb_init(&dev->m_context);
    if (r == LIBUSB_SUCCESS)
        r = libusb_wrap_sys_device(dev->m_context, intptr_t(fd), &dev->m_handle);
    if (r != LIBUSB_SUCCESS) {
        dev->m_handle = nullptr;
        error = usbError("Cannot open the Pluto", r);
        return nullptr;
    }
#else
    (void)abort;
    int r = libusb_init(&dev->m_context);
    if (r != LIBUSB_SUCCESS) {
        dev->m_context = nullptr;
        error = usbError("libusb_init", r);
        return nullptr;
    }
    libusb_device** devices = nullptr;
    const long long count = libusb_get_device_list(dev->m_context, &devices);
    int openError = LIBUSB_ERROR_NO_DEVICE;
    for (long long i = 0; i < count && !dev->m_handle; i++) {
        libusb_device_descriptor d;
        if (libusb_get_device_descriptor(devices[i], &d) != LIBUSB_SUCCESS || !isPluto(d))
            continue;
        r = libusb_open(devices[i], &dev->m_handle);
        if (r != LIBUSB_SUCCESS) {
            dev->m_handle = nullptr;
            if (r != LIBUSB_ERROR_NOT_SUPPORTED)
                openError = r;
            continue;
        }
        if (!serial.empty() && usbString(dev->m_handle, d.iSerialNumber) != serial) {
            libusb_close(dev->m_handle);
            dev->m_handle = nullptr;
        }
    }
    if (devices)
        libusb_free_device_list(devices, 1);
    if (!dev->m_handle) {
        if (openError == LIBUSB_ERROR_NO_DEVICE)
            error = serial.empty() ? "No Pluto found on USB" : "The selected Pluto is not connected";
        else if (openError == LIBUSB_ERROR_ACCESS)
            error = "No permission to use the Pluto over USB (udev rule, see the README)";
        else
            error = usbError("Cannot open the Pluto", openError);
        return nullptr;
    }
#endif
    if (!dev->claim(error))
        return nullptr;
    return dev;
}

bool IioUsbDevice::claim(std::string& error)
{
    libusb_config_descriptor* config = nullptr;
    int r = libusb_get_active_config_descriptor(libusb_get_device(m_handle), &config);
    if (r != LIBUSB_SUCCESS) {
        error = usbError("USB configuration", r);
        return false;
    }
    for (int i = 0; i < int(config->bNumInterfaces) && m_interface < 0; i++) {
        if (config->interface[i].num_altsetting < 1)
            continue;
        const libusb_interface_descriptor& d = config->interface[i].altsetting[0];
        if (usbString(m_handle, d.iInterface) != "IIO")
            continue;
        std::vector<Endpoints> eps;
        // pairs of endpoints: input, output, input, output...
        for (int e = 0; e + 1 < int(d.bNumEndpoints); e += 2) {
            Endpoints p;
            p.in = d.endpoint[e].bEndpointAddress;
            p.out = d.endpoint[e + 1].bEndpointAddress;
            if (!(p.in & LIBUSB_ENDPOINT_IN) || (p.out & LIBUSB_ENDPOINT_IN))
                break;
            eps.push_back(p);
        }
        if (eps.size() >= 2) {
            m_interface = d.bInterfaceNumber;
            m_endpoints = eps;
        }
    }
    libusb_free_config_descriptor(config);
    if (m_interface < 0) {
        error = "This Pluto has no IIO interface on USB: use its network address instead";
        return false;
    }
    libusb_set_auto_detach_kernel_driver(m_handle, 1);
    r = libusb_claim_interface(m_handle, m_interface);
    if (r != LIBUSB_SUCCESS) {
        error = r == LIBUSB_ERROR_BUSY ? std::string("The Pluto is in use by another program")
                                       : usbError("USB interface", r);
        return false;
    }
    m_claimed = true;
    r = control(kResetPipes, 0);
    if (r < 0) {
        error = usbError("USB pipes", r);
        return false;
    }
    return true;
}

int IioUsbDevice::control(uint8_t request, uint16_t value)
{
    return libusb_control_transfer(m_handle, uint8_t(LIBUSB_REQUEST_TYPE_VENDOR) | uint8_t(LIBUSB_RECIPIENT_INTERFACE),
                                   request, value, uint16_t(m_interface), nullptr, 0, 1000);
}

std::unique_ptr<IioLink> IioUsbDevice::openPipe(const std::shared_ptr<IioUsbDevice>& device, std::string& error)
{
    for (size_t i = 0; i < device->m_endpoints.size(); i++) {
        if (device->m_endpoints[i].used)
            continue;
        const int r = device->control(kOpenPipe, uint16_t(i));
        if (r < 0) {
            error = usbError("USB pipe", r);
            return nullptr;
        }
        device->m_endpoints[i].used = true;
        return std::make_unique<UsbPipe>(device, i);
    }
    error = "No free USB pipe on the Pluto";
    return nullptr;
}

IioUsbDevice::~IioUsbDevice()
{
    if (m_handle) {
        if (m_claimed)
            libusb_release_interface(m_handle, m_interface);
        libusb_close(m_handle);
    }
    if (m_context)
        libusb_exit(m_context);
#if defined(__ANDROID__)
    if (m_androidFd >= 0)
        android::closeUsbRadio(m_androidFd);
#endif
}

} // namespace sdr4atv
