// SPDX-License-Identifier: GPL-3.0-or-later
#include "HackRfCommon.h"

#include <libhackrf/hackrf.h>

#if defined(__ANDROID__)
#include "../platform/AndroidPlatform.h"
#endif

#include <algorithm>
#include <mutex>

namespace sdr4atv {

namespace {

std::mutex g_mutex;
int g_initCount = 0;
std::vector<std::string> g_used; // serial numbers of the open devices

bool hackrfInit(std::string* error)
{
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_initCount == 0) {
        const int r = hackrf_init();
        if (r != HACKRF_SUCCESS) {
            if (error)
                *error = hackRfError("hackrf_init", r);
            return false;
        }
    }
    g_initCount++;
    return true;
}

void hackrfExit()
{
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_initCount > 0 && --g_initCount == 0)
        hackrf_exit();
}

bool inUse(const std::string& serial)
{
    std::lock_guard<std::mutex> lk(g_mutex);
    return std::find(g_used.begin(), g_used.end(), serial) != g_used.end();
}

const char* boardName(int id)
{
    switch (id) {
    case USB_BOARD_ID_HACKRF_ONE:
        return "HackRF One";
    case USB_BOARD_ID_JAWBREAKER:
        return "Jawbreaker";
    case USB_BOARD_ID_RAD1O:
        return "rad1o";
    default:
        return "HackRF";
    }
}

std::vector<HackRfDeviceInfo> enumerate()
{
    std::vector<HackRfDeviceInfo> out;
    hackrf_device_list_t* list = hackrf_device_list();
    if (!list)
        return out;
    for (int i = 0; i < list->devicecount; i++)
        out.push_back({ list->serial_numbers[i] ? list->serial_numbers[i] : "", boardName(list->usb_board_ids[i]) });
    hackrf_device_list_free(list);
    return out;
}

} // namespace

std::string hackRfError(const char* what, int code)
{
    return std::string(what) + ": " + hackrf_error_name(static_cast<hackrf_error>(code));
}

std::vector<HackRfDeviceInfo> listHackRfs(std::string* error)
{
#if defined(__ANDROID__)
    // libusb cannot enumerate USB devices on Android: ask the USB manager.
    // The serial number is only readable once the user allowed access.
    (void)error;
    std::vector<HackRfDeviceInfo> out;
    for (const auto& a : android::listUsbRadios(android::UsbRadio::HackRf))
        out.push_back({ std::string(), a.product });
    return out;
#else
    if (!hackrfInit(error))
        return {};
    const auto out = enumerate();
    hackrfExit();
    return out;
#endif
}

bool HackRfHandle::open(const std::string& serial, const std::atomic<bool>& abort, std::string& error)
{
    close();
    if (!hackrfInit(&error))
        return false;
#if defined(__ANDROID__)
    (void)serial; // not readable before the permission
    m_fd = android::openUsbRadio(android::UsbRadio::HackRf, abort);
    if (m_fd < 0) {
        error = m_fd == android::RadioInUse
                    ? "The HackRF cannot receive and transmit at the same time: choose another radio for one of them"
                : m_fd == android::NoRadio ? "No HackRF found: plug it in with a USB OTG adapter"
                                           : "Allow SDR4ATV to use the HackRF in the Android dialog, then start again";
        hackrfExit();
        return false;
    }
    const int r = hackrf_open_by_fd(m_fd, &m_dev);
    if (r != HACKRF_SUCCESS)
        android::closeUsbRadio(m_fd);
    const std::string chosen = std::to_string(m_fd);
#else
    (void)abort;
    std::string chosen = serial;
    if (serial.empty()) {
        bool busy = false;
        for (const auto& d : enumerate()) {
            if (inUse(d.serial))
                busy = true;
            else if (chosen.empty())
                chosen = d.serial;
        }
        if (chosen.empty()) {
            error = busy ? "The HackRF cannot receive and transmit at the same time: choose another radio for one of them"
                         : "No HackRF found: check the USB connection and the permissions";
            hackrfExit();
            return false;
        }
    } else if (inUse(serial)) {
        error = "The HackRF cannot receive and transmit at the same time: choose another radio for one of them";
        hackrfExit();
        return false;
    }
    const int r = hackrf_open_by_serial(chosen.c_str(), &m_dev);
#endif
    if (r != HACKRF_SUCCESS) {
        error = hackRfError("Cannot open the HackRF", r);
        m_dev = nullptr;
        hackrfExit();
        return false;
    }
    m_used = chosen;
    std::lock_guard<std::mutex> lk(g_mutex);
    g_used.push_back(m_used);
    return true;
}

void HackRfHandle::close()
{
    if (!m_dev)
        return;
    hackrf_close(m_dev);
    m_dev = nullptr;
#if defined(__ANDROID__)
    android::closeUsbRadio(m_fd);
#endif
    {
        std::lock_guard<std::mutex> lk(g_mutex);
        const auto it = std::find(g_used.begin(), g_used.end(), m_used);
        if (it != g_used.end())
            g_used.erase(it);
    }
    hackrfExit();
}

} // namespace sdr4atv
