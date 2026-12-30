// SPDX-License-Identifier: GPL-3.0-or-later
//
// Teletext level 1 pages (ETS 300 706): the page itself, the national
// character sets, the .tti file format and the interpretation of the
// spacing attributes. No Qt here: used by the analogue modulator, by the DVB
// multiplexer and by the page editor.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace sdr4atv {

// Spacing attributes: control codes that take one character position
namespace tt {
enum Code : uint8_t {
    AlphaBlack = 0x00, AlphaRed, AlphaGreen, AlphaYellow, AlphaBlue, AlphaMagenta, AlphaCyan, AlphaWhite,
    Flash = 0x08, Steady = 0x09, EndBox = 0x0A, StartBox = 0x0B,
    NormalSize = 0x0C, DoubleHeight = 0x0D, DoubleWidth = 0x0E, DoubleSize = 0x0F,
    MosaicBlack = 0x10, MosaicRed, MosaicGreen, MosaicYellow, MosaicBlue, MosaicMagenta, MosaicCyan, MosaicWhite,
    Conceal = 0x18, ContiguousMosaics = 0x19, SeparatedMosaics = 0x1A, Escape = 0x1B,
    BlackBackground = 0x1C, NewBackground = 0x1D, HoldMosaics = 0x1E, ReleaseMosaics = 0x1F,
};
} // namespace tt

struct TeletextPage {
    static constexpr int kRows = 25; // row 0 (the header) is made by the transmitter
    static constexpr int kCols = 40;
    using Row = std::array<uint8_t, kCols>; // 7-bit codes, control codes included

    int number = 0x100; // 0x100..0x8FF, as shown (page 100 = 0x100)
    int subpage = 0;    // 0 = no subpages, else 1..79
    std::string description;
    std::array<Row, kRows> text;

    bool enabled = true;         // transmitted
    bool subtitle = false;       // C6
    bool newsflash = false;      // C5
    bool suppressHeader = false; // C7
    bool inhibitDisplay = false; // C10
    // National option C12-C14 as in .tti files: 0 English, 1 French,
    // 2 Swedish/Finnish/Hungarian, 3 Czech/Slovak, 4 German,
    // 5 Portuguese/Spanish, 6 Italian
    int charset = 0;
    std::array<int, 6> links{};  // Fastext: red, green, yellow, cyan, spare, index (0 = none)
    int cycleTime = 0;           // seconds (or transmissions) before the next subpage, 0 = default
    bool cycleCounts = false;    // cycleTime counts transmissions
    bool automatic = false;      // written by SDR4ATV from the settings

    TeletextPage();
    bool rowEmpty(int row) const;
    void clear();
    // Writes text from (row, col); characters outside the national set are
    // replaced by their unaccented form, or a space.
    void put(int row, int col, const std::string& utf8);
    bool sameContent(const TeletextPage& o) const; // what is transmitted, description excluded
};

inline bool operator<(const TeletextPage& a, const TeletextPage& b)
{
    return a.number != b.number ? a.number < b.number : a.subpage < b.subpage;
}

// ---- character sets ----
constexpr int kTeletextCharsets = 7;
// Unicode character of a displayable code (0x20..0x7F) in alphanumeric mode
char32_t teletextToUnicode(uint8_t code, int charset);
// Code of a character, -1 when the set has none
int teletextFromUnicode(char32_t c, int charset);
// Same, with accents removed when needed (' ' as the last resort)
uint8_t teletextNearest(char32_t c, int charset);
std::u32string utf8ToUnicode(const std::string& s);

// ---- .tti files (MRG / wxTED / vbit2) ----
// Adds the pages of a file to "pages". False when the data is not a .tti file.
bool parseTti(const std::string& data, std::vector<TeletextPage>& pages);
std::string writeTti(const std::vector<TeletextPage>& pages);

// ---- display (level 1 decoder) ----
struct TeletextCell {
    uint8_t code = 0x20;   // character or mosaic to show (held mosaics included)
    uint8_t fg = 7, bg = 0; // 0 black, red, green, yellow, blue, magenta, cyan, 7 white
    bool mosaic = false;
    bool separated = false;
    bool flash = false;
    bool conceal = false;
    bool boxed = false;
    bool doubleHeight = false;
    bool doubleWidth = false;
    bool control = false;  // the position holds a spacing attribute
};
// Double height is ignored in rows 0, 23 and 24, which have no row below them
inline bool teletextDoubleHeightAllowed(int rowNumber) { return rowNumber >= 1 && rowNumber <= 22; }
std::array<TeletextCell, TeletextPage::kCols> decodeTeletextRow(const TeletextPage::Row& row, int rowNumber = 1);
// The row hides the next one
bool teletextRowHasDoubleHeight(const TeletextPage::Row& row, int rowNumber = 1);
inline bool isMosaicCode(uint8_t c) { return (c >= 0x20 && c < 0x40) || (c >= 0x60 && c < 0x80); }

} // namespace sdr4atv
