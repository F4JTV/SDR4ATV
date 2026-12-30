// SPDX-License-Identifier: GPL-3.0-or-later
//
// Transmission of teletext pages (ETS 300 706): the pages shared between the
// editor and the transmitters, and the packet carousel that feeds either the
// VBI lines of the analogue modes or the DVB teletext stream.
#pragma once

#include "TeletextPage.h"

#include <atomic>
#include <ctime>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace sdr4atv {

struct TeletextSet {
    std::vector<TeletextPage> pages;
    std::string label = "SDR4ATV"; // start of the header row, 8 characters
};

// The pages on air. The editor replaces them at any time, a carousel picks
// up the change at its next page.
class TeletextFeed
{
public:
    void set(TeletextSet s);
    std::shared_ptr<const TeletextSet> get() const;
    unsigned version() const { return m_version; }

private:
    mutable std::mutex m_mutex;
    std::shared_ptr<const TeletextSet> m_set = std::make_shared<TeletextSet>();
    std::atomic<unsigned> m_version{ 1 };
};

// Header row text (32 characters): label, page number, date and clock
std::string teletextHeaderText(const std::string& label, int page, std::time_t t);

class TeletextCarousel
{
public:
    using Packet = std::array<uint8_t, 42>; // address and data, bit 0 sent first

    // latency: seconds between next() and the transmission, for the clock
    explicit TeletextCarousel(std::shared_ptr<const TeletextFeed> feed, double latency = 0.0);

    // Next packet for a position "time" seconds in the programme. Returns
    // false when there is nothing to send there. subtitle: the packet belongs
    // to a subtitle page.
    bool next(double time, Packet& out, bool* subtitle = nullptr);

private:
    struct Sub {
        TeletextPage page;
        std::vector<Packet> rows;  // display rows
        bool haveLinks = false;
        bool erase = true;         // clear the old page at the next transmission
        bool updated = false;      // changed by the editor since it was last sent
    };
    struct Group { // one page number
        int number = 0;
        std::vector<Sub> subs;
        size_t current = 0;
        double nextChange = -1.0;
        double lastStart = -1.0;   // last header sent, -1: not yet, or changed since
        int sent = 0;
    };
    struct Magazine {
        std::vector<Group> groups;
        size_t group = 0;
        int step = 0; // 0 = header, 1 = links, 2.. = rows
        bool filler = false;
        double headerTime = 0.0;

        bool busy() const { return filler || step > 0; } // in the middle of a page
    };

    void rebuild();
    bool nextMagazine(int m, double time, std::time_t wall, Packet& out, bool& subtitle);
    void endOfPage(Magazine& mag, double time);

    std::shared_ptr<const TeletextFeed> m_feed;
    double m_latency;
    unsigned m_version = 0;
    std::string m_label;
    std::array<Magazine, 8> m_mags; // index = magazine & 7
    int m_next = 1;
    std::time_t m_lastSecond = 0;
};

} // namespace sdr4atv
