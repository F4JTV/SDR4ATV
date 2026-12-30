// SPDX-License-Identifier: GPL-3.0-or-later
#include "TeletextDecoder.h"

#include <algorithm>

namespace sdr4atv {

namespace {

// Hamming 8/4: the four data bits, one wrong bit corrected; -1 beyond
int hamming(uint8_t b)
{
    static const auto table = [] {
        const uint8_t code[16] = { 0x15, 0x02, 0x49, 0x5E, 0x64, 0x73, 0x38, 0x2F,
                                   0xD0, 0xC7, 0x8C, 0x9B, 0xA1, 0xB6, 0xFD, 0xEA };
        std::array<int8_t, 256> t;
        t.fill(-1);
        for (int v = 0; v < 16; v++) {
            t[code[v]] = int8_t(v);
            for (int bit = 0; bit < 8; bit++)
                t[size_t(code[v] ^ (1 << bit))] = int8_t(v);
        }
        return t;
    }();
    return table[b];
}

bool oddParity(uint8_t b)
{
    b ^= b >> 4;
    b ^= b >> 2;
    b ^= b >> 1;
    return b & 1;
}

bool shown(int page) { return (page & 15) <= 9 && ((page >> 4) & 15) <= 9; }

// Page of a link: six Hamming bytes, the magazine relative to that of the packet
int linkedPage(const uint8_t* d, int magazine)
{
    int v[6];
    for (int i = 0; i < 6; i++)
        if ((v[i] = hamming(d[i])) < 0)
            return 0;
    const int page = v[1] << 4 | v[0], m = magazine ^ ((v[3] >> 3) | (v[5] >> 2) << 1);
    return shown(page) ? ((m & 7) ? (m & 7) : 8) << 8 | page : 0;
}

} // namespace

void TeletextDecoder::clear()
{
    for (Current& c : m_current)
        c.active = false;
    std::lock_guard<std::mutex> lk(m_mutex);
    m_pages.clear();
    m_haveHeader = false;
    m_initial = 0;
    m_station.clear();
    m_changes++;
}

// A page is only shown once it is complete, which the next header tells
void TeletextDecoder::finish(Current& c)
{
    if (!c.active)
        return;
    c.active = false;
    std::lock_guard<std::mutex> lk(m_mutex);
    Stored& s = m_pages[c.page.number];
    if (s.subs.size() < 100 || s.subs.count(c.page.subpage))
        s.subs[c.page.subpage] = c.page;
    s.last = c.page.subpage;
    m_changes++;
}

void TeletextDecoder::headerPacket(int magazine, const Packet& p)
{
    int d[8];
    for (int i = 0; i < 8; i++)
        d[i] = hamming(p[size_t(i + 2)]);
    const bool serial = d[7] >= 0 && (d[7] & 1); // C11: one magazine after the other
    for (size_t m = 0; m < m_current.size(); m++)
        if (serial || int(m) == magazine)
            finish(m_current[m]);
    if (std::any_of(d, d + 8, [](int v) { return v < 0; }))
        return;

    bool clean = true;
    TeletextPage::Row row;
    row.fill(0x20);
    for (size_t i = 8; i < row.size(); i++) {
        clean = clean && oddParity(p[i + 2]);
        row[i] = p[i + 2] & 0x7F;
    }
    if (clean) {
        std::lock_guard<std::mutex> lk(m_mutex);
        if (!m_haveHeader || m_header != row) {
            m_header = row;
            m_haveHeader = true;
            m_changes++;
        }
    }

    const int page = d[1] << 4 | d[0];
    if (!shown(page))
        return; // time filling, or data that is not a page
    Current& c = m_current[size_t(magazine)];
    const int number = (magazine ? magazine : 8) << 8 | page;
    const int tens = d[3] & 7;
    const int subpage = d[2] <= 9 ? tens * 10 + d[2] : 100 + tens * 16 + d[2]; // 1 to 79, or a code of its own
    TeletextPage next;
    if (!(d[3] & 8)) { // C4 not set: rows not sent again stay
        std::lock_guard<std::mutex> lk(m_mutex);
        const auto it = m_pages.find(number);
        if (it != m_pages.end()) {
            const auto s = it->second.subs.find(subpage);
            if (s != it->second.subs.end())
                next = s->second;
        }
    }
    next.number = number;
    next.subpage = subpage;
    next.newsflash = d[5] & 4;
    next.subtitle = d[5] & 8;
    next.suppressHeader = d[6] & 1;
    next.inhibitDisplay = d[6] & 8;
    next.charset = std::min(d[7] >> 1, kTeletextCharsets - 1);
    next.text[0] = row;
    c.page = next;
    c.active = true;
}

void TeletextDecoder::packet(const Packet& p)
{
    const int a = hamming(p[0]), b = hamming(p[1]);
    if (a < 0 || b < 0)
        return;
    const int magazine = a & 7, row = b << 1 | a >> 3;
    if (row == 0) {
        headerPacket(magazine, p);
        return;
    }
    if (row == 30) { // broadcasting service data
        const int designation = hamming(p[2]);
        if (magazine == 0 && (designation == 0 || designation == 1)) {
            const int initial = linkedPage(&p[3], 0);
            std::string name;
            for (size_t i = 22; i < 42; i++)
                name += oddParity(p[i]) && (p[i] & 0x7F) >= 0x20 ? char(p[i] & 0x7F) : ' ';
            name.erase(name.find_last_not_of(' ') + 1);
            std::lock_guard<std::mutex> lk(m_mutex);
            if (initial != m_initial || name != m_station) {
                m_initial = initial;
                m_station = name;
                m_changes++;
            }
        }
        return;
    }
    Current& c = m_current[size_t(magazine)];
    if (!c.active)
        return;
    if (row < TeletextPage::kRows) {
        for (size_t i = 0; i < size_t(TeletextPage::kCols); i++)
            if (oddParity(p[i + 2])) // a damaged character: what was there stays
                c.page.text[size_t(row)][i] = p[i + 2] & 0x7F;
    } else if (row == 27 && hamming(p[2]) == 0) {
        for (size_t i = 0; i < c.page.links.size(); i++)
            c.page.links[i] = linkedPage(&p[3 + 6 * i], magazine);
    }
}

std::vector<int> TeletextDecoder::pages() const
{
    std::vector<int> out;
    std::lock_guard<std::mutex> lk(m_mutex);
    for (const auto& p : m_pages)
        out.push_back(p.first);
    return out;
}

std::vector<int> TeletextDecoder::subpages(int number) const
{
    std::vector<int> out;
    std::lock_guard<std::mutex> lk(m_mutex);
    const auto it = m_pages.find(number);
    if (it != m_pages.end())
        for (const auto& s : it->second.subs)
            out.push_back(s.first);
    return out;
}

bool TeletextDecoder::page(int number, int subpage, TeletextPage& out) const
{
    std::lock_guard<std::mutex> lk(m_mutex);
    const auto it = m_pages.find(number);
    if (it == m_pages.end())
        return false;
    const auto s = it->second.subs.find(subpage < 0 ? it->second.last : subpage);
    if (s == it->second.subs.end())
        return false;
    out = s->second;
    return true;
}

TeletextPage::Row TeletextDecoder::header() const
{
    std::lock_guard<std::mutex> lk(m_mutex);
    TeletextPage::Row row;
    row.fill(0x20);
    return m_haveHeader ? m_header : row;
}

int TeletextDecoder::initialPage() const
{
    std::lock_guard<std::mutex> lk(m_mutex);
    return m_initial;
}

std::string TeletextDecoder::station() const
{
    std::lock_guard<std::mutex> lk(m_mutex);
    return m_station;
}

void dvbTeletextPackets(const uint8_t* data, size_t n, std::vector<TeletextDecoder::Packet>& out)
{
    if (n < 1 || data[0] < 0x10 || data[0] > 0x1F) // EBU data
        return;
    const auto reversed = [](uint8_t b) {
        b = uint8_t((b >> 4) | (b << 4));
        b = uint8_t(((b & 0xCC) >> 2) | ((b & 0x33) << 2));
        return uint8_t(((b & 0xAA) >> 1) | ((b & 0x55) << 1));
    };
    for (size_t i = 1; i + 2 <= n;) {
        const uint8_t id = data[i];
        const size_t length = data[i + 1];
        i += 2;
        if (i + length > n)
            return;
        if ((id == 0x02 || id == 0x03) && length >= 44) { // teletext, subtitles
            TeletextDecoder::Packet p;
            std::transform(data + i + 2, data + i + 44, p.begin(), reversed);
            out.push_back(p);
        }
        i += length;
    }
}

} // namespace sdr4atv
