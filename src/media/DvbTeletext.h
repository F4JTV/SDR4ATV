// SPDX-License-Identifier: GPL-3.0-or-later
//
// Teletext in DVB transport streams (EN 300 472): the packets of the
// carousel as data units of private PES packets, and the descriptor data.
#pragma once

#include "../teletext/TeletextCarousel.h"

#include <cstdint>
#include <string>
#include <vector>

namespace sdr4atv {

// Teletext share of a multiplex: "units" teletext lines in one PES packet
// every "frames" pictures of 40 ms. The PES packet fills whole TS packets.
struct TeletextRate {
    int units = 15;
    int frames = 1;
    double bitrate() const { return (units + 1) / 4 * 1504.0 * 25.0 / frames; }
};
TeletextRate teletextRate(double muxrate);

// PES payload (data_identifier and data units) for the picture at "time"
// seconds, with as many stuffing units as needed.
std::vector<uint8_t> dvbTeletextPayload(TeletextCarousel& carousel, double time, int units);

// Pages announced in the PMT: the initial page, then the subtitle pages.
// data: two bytes per page as in the teletext descriptor; languages: one
// code per page, comma-separated.
void teletextDescriptorData(const TeletextSet& set, const std::string& language, std::vector<uint8_t>& data,
                            std::string& languages);

} // namespace sdr4atv
