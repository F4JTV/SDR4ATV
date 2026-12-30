// SPDX-License-Identifier: GPL-3.0-or-later
#include "TeletextCarousel.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace sdr4atv {

void TeletextFeed::set(TeletextSet s)
{
    auto p = std::make_shared<const TeletextSet>(std::move(s));
    std::lock_guard<std::mutex> lk(m_mutex);
    m_set = std::move(p);
    m_version++;
}

std::shared_ptr<const TeletextSet> TeletextFeed::get() const
{
    std::lock_guard<std::mutex> lk(m_mutex);
    return m_set;
}

namespace {

constexpr uint8_t kHamming84[16] = { 0x15, 0x02, 0x49, 0x5E, 0x64, 0x73, 0x38, 0x2F,
                                     0xD0, 0xC7, 0x8C, 0x9B, 0xA1, 0xB6, 0xFD, 0xEA };

uint8_t oddParity(uint8_t c)
{
    uint8_t b = c & 0x7F, n = b;
    n ^= n >> 4;
    n ^= n >> 2;
    n ^= n >> 1;
    return (n & 1) ? b : uint8_t(b | 0x80);
}

void address(TeletextCarousel::Packet& p, int magazine, int row)
{
    p[0] = kHamming84[((row & 1) << 3) | (magazine & 7)];
    p[1] = kHamming84[(row >> 1) & 15];
}

// Page and subcode of a link or of the initial page. Magazine bits relative
// to the magazine of the packet.
void pageLink(uint8_t* d, int page, int subcode, int magazine)
{
    const int rel = ((page >> 8) ^ magazine) & 7;
    d[0] = kHamming84[page & 15];
    d[1] = kHamming84[(page >> 4) & 15];
    d[2] = kHamming84[subcode & 15];
    d[3] = kHamming84[((rel & 1) << 3) | ((subcode >> 4) & 7)];
    d[4] = kHamming84[(subcode >> 8) & 15];
    d[5] = kHamming84[(((rel >> 1) & 3) << 2) | ((subcode >> 12) & 3)];
}

// Page check word (9.6.1)
uint16_t crc(uint16_t c, const uint8_t* data, size_t n)
{
    while (n--) {
        uint8_t b = *data++;
        for (int i = 0; i < 8; i++, b = uint8_t(b << 1)) {
            const unsigned bit = ((c >> 15) ^ (c >> 11) ^ (c >> 8) ^ (c >> 6) ^ (b >> 7)) & 1u;
            c = uint16_t((c << 1) | bit);
        }
    }
    return c;
}

std::tm localTime(std::time_t t)
{
    std::tm tm{};
#if defined(_WIN32)
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    return tm;
}

std::tm utcTime(std::time_t t)
{
    std::tm tm{};
#if defined(_WIN32)
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    return tm;
}

// Days since 17 November 1858
int modifiedJulianDay(std::time_t t) { return int(t / 86400) + 40587; }

} // namespace

std::string teletextHeaderText(const std::string& label, int page, std::time_t t)
{
    // Not strftime(): a localised day or month name ("sam.", "déc.") would
    // not fit in the 32 characters, nor in the teletext character set.
    static const char* const days[] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
    static const char* const months[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                          "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    std::string l;
    for (char32_t c : utf8ToUnicode(label))
        l.push_back(char(teletextNearest(c, 0)));
    l.resize(8, ' ');
    const std::tm tm = localTime(t);
    char b[64];
    std::snprintf(b, sizeof(b), " %03X %s %02d %s\x03%02d:%02d:%02d", unsigned(page), days[tm.tm_wday % 7],
                  tm.tm_mday, months[tm.tm_mon % 12], tm.tm_hour, tm.tm_min, tm.tm_sec);
    std::string s = l + b;
    s.resize(32, ' ');
    return s;
}

TeletextCarousel::TeletextCarousel(std::shared_ptr<const TeletextFeed> feed, double latency)
    : m_feed(std::move(feed)), m_latency(latency)
{
    rebuild();
}

void TeletextCarousel::rebuild()
{
    m_version = m_feed->version();
    const auto set = m_feed->get();
    m_label = set->label;
    std::array<Magazine, 8> old;
    old.swap(m_mags);

    std::vector<TeletextPage> pages = set->pages;
    std::stable_sort(pages.begin(), pages.end());
    for (const TeletextPage& p : pages) {
        if (!p.enabled || p.number < 0x100 || p.number > 0x8FE || (p.number & 0xFF) == 0xFF)
            continue;
        Magazine& mag = m_mags[size_t((p.number >> 8) & 7)];
        if (mag.groups.empty() || mag.groups.back().number != p.number) {
            mag.groups.emplace_back();
            mag.groups.back().number = p.number;
        }
        Group& g = mag.groups.back();
        if (!g.subs.empty() && g.subs.back().page.subpage == p.subpage)
            continue; // the same page twice
        g.subs.emplace_back();
        Sub& s = g.subs.back();
        s.page = p;
        for (int r = 1; r < TeletextPage::kRows; r++) {
            if (p.rowEmpty(r))
                continue;
            Packet k;
            address(k, p.number >> 8, r);
            std::transform(p.text[size_t(r)].begin(), p.text[size_t(r)].end(), k.begin() + 2, oddParity);
            s.rows.push_back(k);
        }
        s.haveLinks = std::any_of(p.links.begin(), p.links.end(), [](int l) { return l != 0; });
    }

    // Carry on where the previous pages were; the decoders must clear and
    // redraw the pages that changed
    for (size_t m = 0; m < m_mags.size(); m++) {
        Magazine& mag = m_mags[m];
        const Magazine& was = old[m];
        for (Group& g : mag.groups) {
            const auto it = std::find_if(was.groups.begin(), was.groups.end(),
                                         [&](const Group& o) { return o.number == g.number; });
            if (it == was.groups.end())
                continue;
            g.current = std::min(it->current, g.subs.size() - 1);
            g.nextChange = it->nextChange;
            g.lastStart = it->lastStart;
            g.sent = it->sent;
            for (Sub& s : g.subs) {
                for (const Sub& o : it->subs) {
                    if (o.page.subpage != s.page.subpage)
                        continue;
                    const bool same = o.page.sameContent(s.page);
                    s.erase = o.erase || !same;
                    s.updated = o.updated || !same;
                    if (!same)
                        g.lastStart = -1.0; // on air first
                }
            }
        }
        mag.filler = was.step > 0 && mag.groups.empty(); // end the page that was being sent
    }
}

void TeletextCarousel::endOfPage(Magazine& mag, double time)
{
    Group& g = mag.groups[mag.group];
    g.sent++;
    if (g.subs.size() > 1) {
        const TeletextPage& p = g.subs[g.current].page;
        const int period = p.cycleTime > 0 ? p.cycleTime : (p.cycleCounts ? 1 : 8);
        if (g.nextChange < 0)
            g.nextChange = time + period;
        if (p.cycleCounts ? g.sent >= period : time >= g.nextChange) {
            g.current = (g.current + 1) % g.subs.size();
            const TeletextPage& n = g.subs[g.current].page;
            g.subs[g.current].erase = true;
            g.sent = 0;
            g.nextChange = time + (n.cycleTime > 0 ? n.cycleTime : 8);
        }
    }
    mag.step = 0;
    // A page ends with the next header of its magazine: send a time-filling
    // one, so that receivers show the page without waiting for the next
    mag.filler = true;
}

bool TeletextCarousel::nextMagazine(int m, double time, std::time_t wall, Packet& out, bool& subtitle)
{
    Magazine& mag = m_mags[size_t(m)];
    auto header = [&](int page, int subcode, const TeletextPage* p, bool erase, bool update) {
        address(out, m, 0);
        out[2] = kHamming84[page & 15];
        out[3] = kHamming84[(page >> 4) & 15];
        out[4] = kHamming84[subcode & 15];
        out[5] = kHamming84[((subcode >> 4) & 7) | (erase ? 8 : 0)];                               // C4
        out[6] = kHamming84[(subcode >> 8) & 15];
        out[7] = kHamming84[((subcode >> 12) & 3) | (p && p->newsflash ? 4 : 0) | (p && p->subtitle ? 8 : 0)];
        out[8] = kHamming84[(p && p->suppressHeader ? 1 : 0) | (update ? 2 : 0) |
                            (p && p->inhibitDisplay ? 8 : 0)];                                     // C7-C10
        out[9] = kHamming84[(p ? p->charset : 0) << 1]; // C11 = 0 (parallel magazines), C12-C14
        const std::string t = teletextHeaderText(m_label, page | ((m ? m : 8) << 8), wall);
        std::transform(t.begin(), t.begin() + 32, out.begin() + 10, [](char c) { return oddParity(uint8_t(c)); });
    };
    subtitle = false;
    if (mag.filler) {
        header(0xFF, 0x3F7F, nullptr, false, false);
        mag.filler = false;
        return true;
    }
    if (mag.groups.empty())
        return false;
    Group& g = mag.groups[mag.group];
    Sub& s = g.subs[g.current];
    const TeletextPage& p = s.page;
    subtitle = p.subtitle;

    if (mag.step == 0) {
        g.lastStart = time;
        const int subcode = (p.subpage / 10) * 16 + p.subpage % 10;
        header(p.number & 0xFF, subcode, &p, s.erase, s.updated);
        s.erase = s.updated = false;
        mag.headerTime = time;
        mag.step = s.haveLinks ? 1 : 2;
        if (!s.haveLinks && s.rows.empty())
            endOfPage(mag, time);
        return true;
    }
    if (mag.step == 1) {
        // X/27/0: Fastext links and page check word, sent before the rows
        address(out, m, 27);
        out[2] = kHamming84[0];
        for (int i = 0; i < 6; i++) {
            const int l = p.links[size_t(i)];
            pageLink(&out[size_t(3 + 6 * i)], l ? l : 0x8FF, 0x3F7F, m);
        }
        out[39] = kHamming84[0x0F];
        const std::string t = teletextHeaderText(m_label, p.number, wall);
        uint8_t head[24];
        std::transform(t.begin(), t.begin() + 24, head, [](char c) { return oddParity(uint8_t(c)); });
        uint16_t c = crc(0, head, sizeof(head));
        for (int r = 1; r <= 25; r++) {
            uint8_t line[40];
            for (size_t i = 0; i < 40; i++)
                line[i] = oddParity(r < TeletextPage::kRows ? p.text[size_t(r)][i] : uint8_t(0x20));
            c = crc(c, line, sizeof(line));
        }
        out[40] = uint8_t(c >> 8);
        out[41] = uint8_t(c & 0xFF);
        mag.step = 2;
        if (s.rows.empty())
            endOfPage(mag, time);
        return true;
    }
    // Display rows: at least 20 ms after the header, the time decoders have
    // to clear the page (page clearing interval)
    if (time - mag.headerTime < 0.0199)
        return false;
    out = s.rows[size_t(mag.step - 2)];
    if (size_t(++mag.step - 2) >= s.rows.size())
        endOfPage(mag, time);
    return true;
}

bool TeletextCarousel::next(double time, Packet& out, bool* subtitle)
{
    bool sub = false;
    if (subtitle)
        *subtitle = false;
    if (m_version != m_feed->version())
        rebuild();
    const std::time_t wall = std::time(nullptr) + std::time_t(m_latency);

    // Packet 8/30 format 1 every second: initial page, date and time
    if (wall != m_lastSecond) {
        m_lastSecond = wall;
        address(out, 8, 30);
        out[2] = kHamming84[0];
        int initial = 0x100;
        for (int m = 1; m <= 8; m++) {
            const Magazine& mag = m_mags[size_t(m & 7)];
            if (!mag.groups.empty()) {
                initial = mag.groups.front().number;
                break;
            }
        }
        pageLink(&out[3], initial, 0x3F7F, 0); // absolute magazine
        out[9] = out[10] = 0x00;                // no network identification code
        const std::tm u = utcTime(wall);
        const std::tm l = localTime(wall);
        int off = (l.tm_hour - u.tm_hour) * 60 + l.tm_min - u.tm_min;
        if (l.tm_yday != u.tm_yday)
            off += (l.tm_year != u.tm_year ? l.tm_year > u.tm_year : l.tm_yday > u.tm_yday) ? 1440 : -1440;
        const int half = std::abs(off) / 30;
        out[11] = uint8_t(0x81 | ((half & 31) << 1) | (off < 0 ? 0x40 : 0));
        const int mjd = modifiedJulianDay(wall);
        auto d2 = [](int v) { return uint8_t(((v / 10 % 10 + 1) << 4) | (v % 10 + 1)); }; // each digit + 1
        out[12] = uint8_t(mjd / 10000 % 10 + 1);
        out[13] = d2(mjd / 100);
        out[14] = d2(mjd);
        out[15] = d2(u.tm_hour);
        out[16] = d2(u.tm_min);
        out[17] = d2(u.tm_sec);
        std::fill(out.begin() + 18, out.begin() + 22, uint8_t(0));
        std::string status; // receivers show it as the name of the station
        for (char32_t c : utf8ToUnicode(m_label))
            status += c > 0x20 && c < 0x7F ? char(c) : ' ';
        status.resize(20, ' ');
        std::transform(status.begin(), status.end(), out.begin() + 22, [](char c) { return oddParity(uint8_t(c)); });
        return true;
    }

    // Magazines are sent in parallel, a page of one between the rows of
    // another. Two pages are kept going, which leaves something to send during
    // the 20 ms after a header; the page that waited longest starts next, so
    // that all of them come back equally often, however the user spread them
    // over the magazines.
    auto send = [&](int m) {
        if (!nextMagazine(m, time, wall, out, sub))
            return false;
        if (subtitle)
            *subtitle = sub;
        return true;
    };
    auto start = [&] {
        int best = -1;
        size_t group = 0;
        double oldest = 0.0;
        for (int m = 0; m < 8; m++) {
            const Magazine& mag = m_mags[size_t(m)];
            for (size_t g = 0; !mag.busy() && g < mag.groups.size(); g++) {
                if (best < 0 || mag.groups[g].lastStart < oldest) {
                    best = m;
                    group = g;
                    oldest = mag.groups[g].lastStart;
                }
            }
        }
        if (best < 0)
            return false;
        m_mags[size_t(best)].group = group;
        return send(best);
    };
    int busy = 0;
    for (int m = 0; m < 8; m++) {
        if (m_mags[size_t(m)].filler) // ends the page at once
            return send(m);
        busy += m_mags[size_t(m)].busy();
    }
    if (busy < 2 && start())
        return true;
    for (int i = 0; i < 8; i++) {
        const int m = m_next;
        m_next = (m_next + 1) & 7;
        if (m_mags[size_t(m)].busy() && send(m))
            return true;
    }
    return start();
}

} // namespace sdr4atv
