// SPDX-License-Identifier: GPL-3.0-or-later
//
// Reception of teletext pages (ETS 300 706, level 1): packets in, from a DVB
// stream or from the lines of an analogue picture, pages out. The other end of
// TeletextCarousel. No Qt here.
#pragma once

#include "TeletextPage.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace sdr4atv {

class TeletextDecoder
{
public:
    using Packet = std::array<uint8_t, 42>; // address and data, bit 0 received first

    void clear();
    void packet(const Packet& p);

    // ---- any thread
    unsigned changes() const { return m_changes; }
    std::vector<int> pages() const; // 0x100.. as shown, in order
    std::vector<int> subpages(int number) const;
    // subpage -1: the last one received. False when the page is not there (yet).
    bool page(int number, int subpage, TeletextPage& out) const;
    // The newest header row: its clock runs whatever the page
    TeletextPage::Row header() const;
    int initialPage() const; // announced by the transmitter, 0 = no
    std::string station() const;

private:
    struct Current {
        bool active = false;
        TeletextPage page;
    };
    struct Stored {
        std::map<int, TeletextPage> subs;
        int last = 0;
    };
    void finish(Current& c);
    void headerPacket(int magazine, const Packet& p);

    std::array<Current, 8> m_current; // one per magazine: they are interleaved

    mutable std::mutex m_mutex; // below
    std::map<int, Stored> m_pages;
    TeletextPage::Row m_header{};
    bool m_haveHeader = false;
    int m_initial = 0;
    std::string m_station;
    std::atomic<unsigned> m_changes{ 0 };
};

// The teletext packets of a DVB teletext PES payload (EN 300 472)
void dvbTeletextPackets(const uint8_t* data, size_t n, std::vector<TeletextDecoder::Packet>& out);

} // namespace sdr4atv
