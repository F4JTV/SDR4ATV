// SPDX-License-Identifier: GPL-3.0-or-later
//
// What a transport stream file needs from the channel, before it is sent.
#pragma once

#include <cstdint>

namespace sdr4atv {

class File;

struct TsFileInfo {
    int packetSize = 188;     // 188, 192 (time stamp before each packet) or 204
    int skip = 0;             // bytes before the 0x47 of a packet
    double bitrate = 0.0;     // bit/s without the stuffing, 0 = unknown
    double late = 0.0;        // s: the most that a packet waits for its turn at the given rate
    // s: how much later than the file says everything has to be shown so that no
    // picture and no sound comes after its time. Not only because of `late`: files are common whose
    // time stamps are already behind their own clock.
    double delay = 0.0;
    int64_t firstPacket = 0;  // where the first picture that can be decoded on its own begins (or its tables)
};

// Reads the beginning of the file (a second at most) as if it were sent at
// `rate` bit/s. Stops as soon as a packet is more than `tooLate` s late.
TsFileInfo inspectTsFile(File& f, double rate, double tooLate);

// Programme clock of a packet, 27 MHz
bool readPcr(const uint8_t* p, int64_t& pcr);

} // namespace sdr4atv
