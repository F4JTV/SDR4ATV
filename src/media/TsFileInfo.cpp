// SPDX-License-Identifier: GPL-3.0-or-later
#include "TsFileInfo.h"
#include "../core/FileIo.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>
#include <vector>

namespace sdr4atv {

bool readPcr(const uint8_t* p, int64_t& pcr)
{
    const int afc = (p[3] >> 4) & 3;
    if (afc < 2 || p[4] == 0 || !(p[5] & 0x10))
        return false;
    const int64_t base = (int64_t(p[6]) << 25) | (int64_t(p[7]) << 17) | (int64_t(p[8]) << 9) |
                         (int64_t(p[9]) << 1) | (p[10] >> 7);
    const int64_t ext = (int64_t(p[10] & 1) << 8) | p[11];
    pcr = base * 300 + ext;
    return true;
}

// Beginning of a picture that needs no other one
static bool startsPicture(const uint8_t* p)
{
    const int afc = (p[3] >> 4) & 3;
    if (!(p[1] & 0x40) || afc != 3 || p[4] == 0 || !(p[5] & 0x40)) // random access indicator
        return false;
    const int at = 5 + p[4];
    return at + 4 <= 188 && p[at] == 0 && p[at + 1] == 0 && p[at + 2] == 1 && (p[at + 3] & 0xF0) == 0xE0;
}

// When a block of picture or sound has to be there, s; negative if unknown
static double dueTime(const uint8_t* p)
{
    const int afc = (p[3] >> 4) & 3;
    const int at = 4 + (afc & 2 ? 1 + p[4] : 0);
    if (!(p[1] & 0x40) || !(afc & 1) || at + 19 > 188)
        return -1.0;
    const uint8_t* q = p + at;
    if (q[0] != 0 || q[1] != 0 || q[2] != 1 || !((q[3] >= 0xC0 && q[3] < 0xF0) || (q[3] == 0xBD && q[8] != 0x24)) ||
        !(q[7] & 0x80))
        return -1.0;
    if (q[7] & 0x40)
        q += 5; // decoding time, after the presentation time
    return double((int64_t((q[9] >> 1) & 7) << 30) | (int64_t(q[10]) << 22) | (int64_t(q[11] >> 1) << 15) |
                  (int64_t(q[12]) << 7) | (q[13] >> 1)) / 90000.0;
}

TsFileInfo inspectTsFile(File& f, double rate, double tooLate)
{
    TsFileInfo info;
    f.rewind();
    std::vector<uint8_t> probe(204 * 8);
    const size_t got = f.read(probe.data(), probe.size());
    static const int kLayouts[4][2] = { { 188, 0 }, { 192, 0 }, { 192, 4 }, { 204, 0 } };
    for (const auto& l : kLayouts) {
        bool ok = got >= size_t(l[0] * 5);
        for (int k = 0; ok && k < 5; k++)
            ok = probe[size_t(k * l[0] + l[1])] == 0x47;
        if (ok) {
            info.packetSize = l[0];
            info.skip = l[1];
            break;
        }
    }
    f.rewind();

    constexpr double kNoPictureAfter = 12.0; // s
    constexpr double kMaxDelay = 3.0;
    struct Block {
        double due = -1.0, end = 0.0; // of the current block; when its last packet leaves
    };
    std::map<int, Block> blocks;
    double worst = -1e9;
    const auto check = [&](const Block& b, double ready) {
        const double behind = ready - b.due;
        if (b.due >= 0.0 && std::fabs(behind) < 6.0) // else another clock
            worst = std::max(worst, behind);
    };
    const auto begin = std::chrono::steady_clock::now();
    const double slot = 1504.0 / rate;
    std::vector<uint8_t> raw(static_cast<size_t>(info.packetSize));
    const uint8_t* p = raw.data() + info.skip;
    int pcrPid = -1;
    int64_t last = 0, packets = 0, data = 0;
    int64_t sent = 0;      // packets between the first and the last clock value
    double duration = 0.0, late = 0.0;
    int64_t tables = -1;   // where the tables begin, since the last picture
    bool found = false;
    for (int64_t index = 0; f.readAll(raw.data(), raw.size()); index++) {
        if ((index & 1023) == 1023 &&
            std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count() > 1.0)
            break;
        const int pid = (p[1] & 0x1F) << 8 | p[2];
        if (pid == 0x1FFF)
            continue;
        packets++;
        int64_t pcr = 0;
        if ((pcrPid < 0 || pid == pcrPid) && readPcr(p, pcr)) {
            if (pcrPid >= 0) {
                const double step = double(pcr - last) / 27e6;
                if (step > 0.0 && step <= 1.0) { // else a cut: the replay goes on at the same rate
                    duration += step;
                    sent += packets - data;
                    late = std::max(0.0, late + double(packets - data) * slot - step);
                    info.late = std::max(info.late, late);
                } else {
                    blocks.clear();
                }
            }
            data = packets;
            pcrPid = pid;
            last = pcr;
            if (info.late > tooLate && duration > 2.0)
                break;
        }
        if (pcrPid >= 0) {
            const double now = double(last) / 27e6 + late + double(packets - data) * slot;
            if (p[1] & 0x40) {
                Block& b = blocks[pid];
                // a picture is complete when the next one begins
                check(b, pid == pcrPid ? now : b.end);
                b.due = dueTime(p);
                b.end = now;
            } else if (const auto it = blocks.find(pid); it != blocks.end()) {
                it->second.end = now;
            }
        }
        if (!found && duration < kNoPictureAfter && (p[1] & 0x40)) {
            if (pid == 0) {
                tables = index;
            } else if (pid == pcrPid) {
                found = startsPicture(p);
                if (found)
                    info.firstPacket = tables >= 0 ? tables : index;
                tables = -1;
            }
        }
    }
    if (duration > 0.2)
        info.bitrate = double(sent) * 1504.0 / duration;
    info.delay = std::clamp(worst > -6.0 ? worst + 0.05 : info.late, 0.0, kMaxDelay);
    f.rewind();
    return info;
}

} // namespace sdr4atv
