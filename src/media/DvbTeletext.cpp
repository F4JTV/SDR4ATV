// SPDX-License-Identifier: GPL-3.0-or-later
#include "DvbTeletext.h"

#include <algorithm>
#include <iterator>

namespace sdr4atv {

TeletextRate teletextRate(double muxrate)
{
    // 150 kbit/s on broadcast multiplexes, down to 19 kbit/s on the
    // narrowest DATV ones
    if (muxrate >= 4e6)
        return { 15, 1 };
    if (muxrate >= 1.5e6)
        return { 7, 1 };
    if (muxrate >= 7e5)
        return { 3, 1 };
    return { 3, 2 };
}

std::vector<uint8_t> dvbTeletextPayload(TeletextCarousel& carousel, double time, int units)
{
    auto reversed = [](uint8_t b) { // transmission order: first bit = most significant bit
        b = uint8_t((b >> 4) | (b << 4));
        b = uint8_t(((b & 0xCC) >> 2) | ((b & 0x33) << 2));
        return uint8_t(((b & 0xAA) >> 1) | ((b & 0x55) << 1));
    };
    std::vector<uint8_t> out;
    out.reserve(size_t(1 + 46 * units));
    out.push_back(0x10); // data_identifier: EBU data
    int sent = 0;
    const int first = (units + 1) / 2; // lines in the first field
    for (int i = 0; i < units; i++) {
        const bool field1 = i < first;
        const int line = 7 + (field1 ? i : i - first); // 7..22, or 320..335 in the second field
        TeletextCarousel::Packet p;
        bool subtitle = false;
        if (!carousel.next(time + ((field1 ? 0 : 313) + line - 1) * 64e-6, p, &subtitle))
            continue;
        out.push_back(subtitle ? 0x03 : 0x02); // data_unit_id: teletext subtitles or not
        out.push_back(0x2C);
        out.push_back(uint8_t(0xC0 | (field1 ? 0x20 : 0x00) | line)); // field_parity, line_offset
        out.push_back(0xE4);                                          // framing code
        std::transform(p.begin(), p.end(), std::back_inserter(out), reversed);
        sent++;
    }
    for (; sent < units; sent++) {
        out.push_back(0xFF);
        out.push_back(0x2C);
        out.insert(out.end(), 44, uint8_t(0xFF));
    }
    return out;
}

void teletextDescriptorData(const TeletextSet& set, const std::string& language, std::vector<uint8_t>& data,
                            std::string& languages)
{
    std::string lang = language;
    lang.resize(3, ' ');
    auto add = [&](int type, int page) {
        data.push_back(uint8_t((type << 3) | ((page >> 8) & 7)));
        data.push_back(uint8_t(page & 0xFF));
        languages += (languages.empty() ? "" : ",") + lang;
    };
    std::vector<int> pages, subtitles;
    for (const TeletextPage& p : set.pages) {
        if (!p.enabled)
            continue;
        auto& l = p.subtitle ? subtitles : pages;
        if (std::find(l.begin(), l.end(), p.number) == l.end())
            l.push_back(p.number);
    }
    std::sort(pages.begin(), pages.end());
    std::sort(subtitles.begin(), subtitles.end());
    add(1, pages.empty() ? 0x100 : pages.front()); // initial page
    for (size_t i = 0; i < subtitles.size() && i < 8; i++)
        add(2, subtitles[i]);
}

} // namespace sdr4atv
