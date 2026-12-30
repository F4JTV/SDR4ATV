// SPDX-License-Identifier: GPL-3.0-or-later
#include "TeletextPage.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>

namespace sdr4atv {

TeletextPage::TeletextPage() { clear(); }

void TeletextPage::clear()
{
    for (Row& r : text)
        r.fill(0x20);
}

bool TeletextPage::rowEmpty(int row) const
{
    const Row& r = text[size_t(row)];
    return std::all_of(r.begin(), r.end(), [](uint8_t c) { return c == 0x20; });
}

void TeletextPage::put(int row, int col, const std::string& utf8)
{
    if (row < 0 || row >= kRows)
        return;
    for (char32_t c : utf8ToUnicode(utf8)) {
        if (col >= kCols)
            break;
        if (col >= 0)
            text[size_t(row)][size_t(col)] = c < 0x20 ? uint8_t(c) : teletextNearest(c, charset);
        col++;
    }
}

bool TeletextPage::sameContent(const TeletextPage& o) const
{
    return number == o.number && subpage == o.subpage && text == o.text && subtitle == o.subtitle &&
           newsflash == o.newsflash && suppressHeader == o.suppressHeader &&
           inhibitDisplay == o.inhibitDisplay && charset == o.charset && links == o.links;
}

// ---------------------------------------------------------------------------
// Latin G0 set and its national option sub-sets (ETS 300 706, tables 35/36)

namespace {

constexpr uint8_t kNationalCodes[13] = { 0x23, 0x24, 0x40, 0x5B, 0x5C, 0x5D, 0x5E,
                                         0x5F, 0x60, 0x7B, 0x7C, 0x7D, 0x7E };
constexpr char32_t kNational[kTeletextCharsets][13] = {
    // English: £ $ @ ← ½ → ↑ # — ¼ ‖ ¾ ÷
    { 0xA3, 0x24, 0x40, 0x2190, 0xBD, 0x2192, 0x2191, 0x23, 0x2014, 0xBC, 0x2016, 0xBE, 0xF7 },
    // French: é ï à ë ê ù î # è â ô û ç
    { 0xE9, 0xEF, 0xE0, 0xEB, 0xEA, 0xF9, 0xEE, 0x23, 0xE8, 0xE2, 0xF4, 0xFB, 0xE7 },
    // Swedish / Finnish / Hungarian: # ¤ É Ä Ö Å Ü _ é ä ö å ü
    { 0x23, 0xA4, 0xC9, 0xC4, 0xD6, 0xC5, 0xDC, 0x5F, 0xE9, 0xE4, 0xF6, 0xE5, 0xFC },
    // Czech / Slovak: # ů č ť ž ý í ř é á ě ú š
    { 0x23, 0x16F, 0x10D, 0x165, 0x17E, 0xFD, 0xED, 0x159, 0xE9, 0xE1, 0x11B, 0xFA, 0x161 },
    // German: # $ § Ä Ö Ü ^ _ ° ä ö ü ß
    { 0x23, 0x24, 0xA7, 0xC4, 0xD6, 0xDC, 0x5E, 0x5F, 0xB0, 0xE4, 0xF6, 0xFC, 0xDF },
    // Portuguese / Spanish: ç $ ¡ á é í ó ú ¿ ü ñ è à
    { 0xE7, 0x24, 0xA1, 0xE1, 0xE9, 0xED, 0xF3, 0xFA, 0xBF, 0xFC, 0xF1, 0xE8, 0xE0 },
    // Italian: £ $ é ° ç → ↑ # ù à ò è ì
    { 0xA3, 0x24, 0xE9, 0xB0, 0xE7, 0x2192, 0x2191, 0x23, 0xF9, 0xE0, 0xF2, 0xE8, 0xEC },
};

int nationalIndex(uint8_t code)
{
    const auto* e = std::find(std::begin(kNationalCodes), std::end(kNationalCodes), code);
    return e == std::end(kNationalCodes) ? -1 : int(e - std::begin(kNationalCodes));
}

// Unaccented forms used when a character is missing from the national set
const char* asciiForm(char32_t c)
{
    static const struct {
        char32_t from, to;
        const char* list;
    } table[] = {
        { 0xC0, 0xC5, "AAAAAA" }, { 0xC7, 0xCF, "CEEEEIIII" }, { 0xD1, 0xD6, "NOOOOO" }, { 0xD8, 0xDD, "OUUUUY" },
        { 0xE0, 0xE5, "aaaaaa" }, { 0xE7, 0xEF, "ceeeeiiii" }, { 0xF1, 0xF6, "nooooo" }, { 0xF8, 0xFD, "ouuuuy" },
    };
    static thread_local char out[2] = { 0, 0 };
    for (const auto& t : table) {
        if (c >= t.from && c <= t.to) {
            out[0] = t.list[c - t.from];
            return out;
        }
    }
    switch (c) {
    case 0x2018: case 0x2019: case 0x2032: case 0xB4: case 0x60: return "'";
    case 0x201C: case 0x201D: case 0xAB: case 0xBB: return "\"";
    case 0x2010: case 0x2011: case 0x2012: case 0x2013: case 0x2014: case 0x2212: return "-";
    case 0x2026: return ".";
    case 0x2022: case 0xB7: return "*";
    case 0xA0: case 0x202F: case 0x2009: return " ";
    case 0x5F: return "-";
    case 0x5B: case 0x7B: return "(";
    case 0x5D: case 0x7D: return ")";
    case 0x5C: return "/";
    case 0x7C: return "!";
    case 0x20AC: return "E";
    case 0x153: return "o";
    case 0x152: return "O";
    default: return nullptr;
    }
}

} // namespace

char32_t teletextToUnicode(uint8_t code, int charset)
{
    code &= 0x7F;
    if (code < 0x20)
        return U' ';
    if (code == 0x7F)
        return 0x25A0; // ■
    const int n = nationalIndex(code);
    return n >= 0 ? kNational[std::clamp(charset, 0, kTeletextCharsets - 1)][n] : char32_t(code);
}

int teletextFromUnicode(char32_t c, int charset)
{
    if (c == 0x25A0)
        return 0x7F;
    const auto& set = kNational[std::clamp(charset, 0, kTeletextCharsets - 1)];
    for (int i = 0; i < 13; i++)
        if (set[i] == c)
            return kNationalCodes[i];
    if (c >= 0x20 && c < 0x7F && nationalIndex(uint8_t(c)) < 0)
        return int(c);
    return -1;
}

uint8_t teletextNearest(char32_t c, int charset)
{
    int k = teletextFromUnicode(c, charset);
    if (k < 0) {
        if (const char* a = asciiForm(c))
            k = teletextFromUnicode(char32_t(static_cast<unsigned char>(a[0])), charset);
    }
    return k < 0 ? uint8_t(0x20) : uint8_t(k);
}

std::u32string utf8ToUnicode(const std::string& s)
{
    std::u32string o;
    for (size_t i = 0; i < s.size();) {
        const auto b = static_cast<unsigned char>(s[i]);
        int n = b < 0x80 ? 0 : (b >> 5) == 6 ? 1 : (b >> 4) == 14 ? 2 : (b >> 3) == 30 ? 3 : -1;
        if (n < 0 || i + size_t(n) >= s.size()) { // not UTF-8, or cut short
            i++;
            continue;
        }
        char32_t c = n == 0 ? b : char32_t(b & (0x3F >> n));
        for (int k = 1; k <= n; k++)
            c = (c << 6) | (static_cast<unsigned char>(s[i + size_t(k)]) & 0x3F);
        o.push_back(c);
        i += size_t(n) + 1;
    }
    return o;
}

// ---------------------------------------------------------------------------
// .tti files

namespace {
int bcd(int v) { return (v / 10) * 16 + v % 10; }
int fromBcd(int v) { return ((v >> 4) & 15) * 10 + (v & 15); }
} // namespace

bool parseTti(const std::string& data, std::vector<TeletextPage>& pages)
{
    TeletextPage page;
    bool havePage = false, any = false;
    auto flush = [&] {
        if (havePage && page.number >= 0x100 && page.number <= 0x8FF)
            pages.push_back(page);
        havePage = false;
    };
    std::string description, lastKey;
    size_t pos = data.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;
    while (pos < data.size()) {
        const size_t e = data.find_first_of("\r\n", pos);
        const std::string line = data.substr(pos, e == std::string::npos ? std::string::npos : e - pos);
        pos = e == std::string::npos ? data.size() : e + 1;
        if (line.size() < 3 || line[2] != ',')
            continue;
        const std::string key = line.substr(0, 2);
        const char* v = line.c_str() + 3;
        const bool justNumbered = lastKey == "PN";
        lastKey = key;
        if (key == "DE") {
            // the title of the next page, or of this one just after its PN line
            description = v;
            if (havePage && justNumbered)
                page.description = description;
            any = true;
        } else if (key == "PN") {
            const long n = std::strtol(v, nullptr, 16);
            const int number = int(n < 0x10000 ? n : n >> 8);
            const bool more = havePage && number == page.number; // a further subpage keeps the settings
            flush();
            if (!more)
                page = TeletextPage();
            page.clear();
            page.description = description;
            page.number = number;
            page.subpage = n < 0x10000 ? 0 : std::min(79, fromBcd(int(n & 0xFF)));
            havePage = any = true;
        } else if (key == "CT") {
            char* t = nullptr;
            page.cycleTime = int(std::clamp(std::strtol(v, &t, 10), 0L, 999L));
            page.cycleCounts = t && t[0] == ',' && (t[1] == 'C' || t[1] == 'c');
        } else if (key == "PS") {
            const long s = std::strtol(v, nullptr, 16);
            page.enabled = (s & 0x8000) != 0;
            page.newsflash = s & 0x0001;
            page.subtitle = s & 0x0002;
            page.suppressHeader = s & 0x0004;
            page.inhibitDisplay = s & 0x0020;
            page.charset = std::min(int((s >> 7) & 7), kTeletextCharsets - 1);
        } else if (key == "FL") {
            const char* p = v;
            for (int& l : page.links) {
                char* t = nullptr;
                const long n = std::strtol(p, &t, 16);
                const int link = int(n > 0x8FF ? n >> 8 : n);
                l = link >= 0x100 && link < 0x8FF ? link : 0;
                if (!t || *t != ',')
                    break;
                p = t + 1;
            }
        } else if (key == "OL") {
            char* t = nullptr;
            const long r = std::strtol(v, &t, 10);
            if (r < 1 || r >= TeletextPage::kRows || !t || *t != ',')
                continue;
            size_t c = 0;
            bool esc = false;
            for (const char* p = t + 1; *p && c < size_t(TeletextPage::kCols); p++) {
                const auto b = static_cast<unsigned char>(*p);
                if (b == 0x1B) {
                    esc = true;
                    continue;
                }
                // control codes: ESC + (code + 0x40), or the code with bit 7 set
                page.text[size_t(r)][c++] = uint8_t(esc ? b & 0x1F : b & 0x7F);
                esc = false;
            }
        }
    }
    flush();
    return any;
}

std::string writeTti(const std::vector<TeletextPage>& pages)
{
    std::string o;
    char b[96];
    for (const TeletextPage& p : pages) {
        std::string d = p.description;
        std::replace_if(d.begin(), d.end(), [](char c) { return c == '\r' || c == '\n'; }, ' ');
        o += "DE," + d + "\r\n";
        std::snprintf(b, sizeof(b), "PN,%03X%02d\r\nSC,%04X\r\n", unsigned(p.number), p.subpage, unsigned(bcd(p.subpage)));
        o += b;
        const unsigned status = (p.enabled ? 0x8000u : 0u) | (p.newsflash ? 1u : 0u) | (p.subtitle ? 2u : 0u) |
                                (p.suppressHeader ? 4u : 0u) | (p.inhibitDisplay ? 0x20u : 0u) |
                                (unsigned(p.charset) << 7);
        std::snprintf(b, sizeof(b), "PS,%04X\r\n", status);
        o += b;
        if (p.cycleTime > 0) {
            std::snprintf(b, sizeof(b), "CT,%d,%c\r\n", p.cycleTime, p.cycleCounts ? 'C' : 'T');
            o += b;
        }
        for (int r = 1; r < TeletextPage::kRows; r++) {
            if (p.rowEmpty(r))
                continue;
            o += "OL," + std::to_string(r) + ",";
            for (uint8_t c : p.text[size_t(r)]) {
                if (c < 0x20) {
                    o.push_back(0x1B);
                    o.push_back(char(c + 0x40));
                } else {
                    o.push_back(char(c));
                }
            }
            o += "\r\n";
        }
        if (p.subpage > 0 || std::any_of(p.links.begin(), p.links.end(), [](int l) { return l != 0; })) {
            o += "FL";
            for (int l : p.links) {
                std::snprintf(b, sizeof(b), ",%x", unsigned(l ? l : 0x8FF));
                o += b;
            }
            o += "\r\n";
        }
    }
    return o;
}

// ---------------------------------------------------------------------------
// Spacing attributes (ETS 300 706, 12.2): "set-at" ones act on their own
// position, "set-after" ones from the next one.

std::array<TeletextCell, TeletextPage::kCols> decodeTeletextRow(const TeletextPage::Row& row, int rowNumber)
{
    std::array<TeletextCell, TeletextPage::kCols> out;
    TeletextCell s; // current state
    bool hold = false;
    uint8_t held = 0x20;
    bool heldSeparated = false;
    int boxCodes = 0;
    for (size_t i = 0; i < row.size(); i++) {
        const uint8_t c = row[i] & 0x7F;
        TeletextCell& o = out[i];
        if (c >= 0x20) {
            s.code = c;
            s.control = false;
            o = s;
            o.mosaic = s.mosaic && isMosaicCode(c);
            if (o.mosaic) {
                held = c;
                heldSeparated = s.separated;
            }
            continue;
        }
        // set-at
        switch (c) {
        case tt::Steady: s.flash = false; break;
        case tt::NormalSize:
            if (s.doubleHeight || s.doubleWidth)
                held = 0x20;
            s.doubleHeight = s.doubleWidth = false;
            break;
        case tt::Conceal: s.conceal = true; break;
        case tt::ContiguousMosaics: s.separated = false; break;
        case tt::SeparatedMosaics: s.separated = true; break;
        case tt::BlackBackground: s.bg = 0; break;
        case tt::NewBackground: s.bg = s.fg; break;
        case tt::HoldMosaics: hold = true; break;
        default: break;
        }
        o = s;
        o.control = true;
        o.mosaic = s.mosaic && hold && held != 0x20;
        o.code = o.mosaic ? held : uint8_t(0x20);
        if (o.mosaic)
            o.separated = heldSeparated;
        // set-after
        if (c < 0x08 || (c >= 0x10 && c < 0x18)) {
            const bool mosaic = c >= 0x10;
            if (mosaic != s.mosaic)
                held = 0x20;
            s.mosaic = mosaic;
            s.fg = c & 7;
            s.conceal = false;
        }
        switch (c) {
        case tt::Flash: s.flash = true; break;
        case tt::DoubleHeight:
        case tt::DoubleWidth:
        case tt::DoubleSize:
            held = 0x20;
            s.doubleHeight = c != tt::DoubleWidth && teletextDoubleHeightAllowed(rowNumber);
            s.doubleWidth = c != tt::DoubleHeight;
            break;
        case tt::ReleaseMosaics: hold = false; break;
        case tt::StartBox: // sent twice: acts between the two codes
            boxCodes = boxCodes < 0 ? 1 : boxCodes + 1;
            if (boxCodes == 1)
                s.boxed = true;
            break;
        case tt::EndBox:
            s.boxed = false;
            boxCodes = 0;
            break;
        default: break;
        }
    }
    return out;
}

bool teletextRowHasDoubleHeight(const TeletextPage::Row& row, int rowNumber)
{
    return teletextDoubleHeightAllowed(rowNumber) && std::any_of(row.begin(), row.end(),
                       [](uint8_t c) { return (c & 0x7F) == tt::DoubleHeight || (c & 0x7F) == tt::DoubleSize; });
}

} // namespace sdr4atv
