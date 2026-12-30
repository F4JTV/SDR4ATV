// SPDX-License-Identifier: GPL-3.0-or-later
//
// Pages written by SDR4ATV itself: 100 index (lists every page), 101 colours
// and graphics, 102 technical information, 888 subtitles.
#pragma once

#include "TeletextPage.h"

#include <string>
#include <utility>
#include <vector>

namespace sdr4atv {

struct TeletextInfo {
    std::string serviceName = "SDR4ATV";
    std::string version;
    std::string mode;      // "PAL B/G, NICAM stereo", "DVB-T 8 MHz"
    std::string frequency; // "21  vision 471.25 MHz"
    std::vector<std::pair<std::string, std::string>> technical; // page 102, name and value
};

// others: the pages of the user, listed in the index. A page number of
// "others" replaces the automatic page of the same number. skip: automatic
// pages the user does not want.
std::vector<TeletextPage> automaticTeletextPages(const TeletextInfo& info,
                                                 const std::vector<TeletextPage>& others = {},
                                                 const std::vector<int>& skip = {});

// An automatic page that the user has changed is a page of the user, but what
// SDR4ATV wrote about the transmission still has to be true: the lines of page
// 102 (System, Frequency, Mode...) and those of the index that give the mode
// and the frequency are recognised by their wording and brought up to date.
// Lines that the user wrote or renamed stay, those that he removed do not come
// back. before: what the page was last written from. Returns true if changed.
bool refreshAutomaticLines(TeletextPage& page, const TeletextInfo& before, const TeletextInfo& now);
// The page has such lines
bool hasAutomaticLines(const TeletextPage& page);

// National character set that has all the characters of a text (0 when none)
int teletextCharsetFor(const std::string& utf8);

} // namespace sdr4atv
