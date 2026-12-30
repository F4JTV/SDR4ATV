// SPDX-License-Identifier: GPL-3.0-or-later
//
// Byte streams to the IIO server (iiod) of a Pluto: a TCP connection (port
// 30431) or one pipe of its "IIO" USB interface. The same text protocol runs
// over both (IioClient).
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

struct libusb_context;
struct libusb_device_handle;

namespace sdr4atv {

class IioLink
{
public:
    virtual ~IioLink() = default;

    virtual bool write(const void* data, size_t n, std::string& error) = 0;
    bool read(void* data, size_t n, std::string& error);
    // Next line that is not empty, without its end of line
    bool readLine(std::string& line, std::string& error);
    // Makes the pending and the next exchanges fail (from any thread)
    virtual void abort() {}

protected:
    // Receives at least one byte, at most 'capacity' (a multiple of 512).
    // 'wanted' is what the caller still needs. 0 on error.
    virtual size_t receive(uint8_t* buffer, size_t wanted, size_t capacity, std::string& error) = 0;

private:
    bool fill(size_t wanted, std::string& error);

    std::vector<uint8_t> m_buffer;
    size_t m_begin = 0, m_end = 0;
};

// "host" or "host:port"; the wait ends early when 'abort' becomes true.
std::unique_ptr<IioLink> connectIioTcp(const std::string& address, const std::atomic<bool>& abort,
                                       std::string& error);

struct IioUsbInfo {
    std::string serial;  // empty: the device could not be opened (permissions, driver)
    std::string product; // "PlutoSDR (ADALM-PLUTO)"
    bool accessible = false;
};

// A Pluto on USB. Every pipe is an independent connection to the server.
class IioUsbDevice
{
public:
    ~IioUsbDevice();
    static std::vector<IioUsbInfo> list();
    // Empty serial number: first device found (abort: ends the wait for the
    // permission, on Android)
    static std::shared_ptr<IioUsbDevice> open(const std::string& serial, const std::atomic<bool>& abort,
                                              std::string& error);

    // The pipes keep the device open
    static std::unique_ptr<IioLink> openPipe(const std::shared_ptr<IioUsbDevice>& device, std::string& error);

private:
    friend class UsbPipe;
    IioUsbDevice() = default;
    bool claim(std::string& error);
    int control(uint8_t request, uint16_t value);

    struct Endpoints {
        uint8_t in = 0, out = 0;
        bool used = false;
    };
    libusb_context* m_context = nullptr;
    libusb_device_handle* m_handle = nullptr;
    int m_interface = -1;
    bool m_claimed = false;
#if defined(__ANDROID__)
    int m_androidFd = -1;
#endif
    std::vector<Endpoints> m_endpoints;
};

} // namespace sdr4atv
