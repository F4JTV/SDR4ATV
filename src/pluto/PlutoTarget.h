// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>

namespace sdr4atv {

// Which Pluto, and how to reach it
struct PlutoTarget {
    bool network = false;
    std::string address;   // network: "pluto.local", "192.168.2.1", "host:port"
    std::string usbSerial; // USB: empty for the first one
};

} // namespace sdr4atv
