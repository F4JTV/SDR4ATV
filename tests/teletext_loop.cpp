// SPDX-License-Identifier: GPL-3.0-or-later
//
// Teletext pages through the DVB transmitter and back through the receiver,
// without and with bit errors, then random data.
//
//   g++ -std=c++17 -O1 -g -fsanitize=address,undefined tests/teletext_loop.cpp
//       src/teletext/Teletext{Decoder,Carousel,Page}.cpp src/media/DvbTeletext.cpp -o teletext_loop
#include "../src/media/DvbTeletext.h"
#include "../src/teletext/TeletextCarousel.h"
#include "../src/teletext/TeletextDecoder.h"

#include <algorithm>
#include <cstdio>
#include <random>

using namespace sdr4atv;

static std::mt19937 rng(1);

static TeletextPage randomPage(int number, int subpage)
{
    TeletextPage p;
    p.number = number;
    p.subpage = subpage;
    p.charset = int(rng() % kTeletextCharsets);
    for (size_t r = 1; r < p.text.size(); r++)
        if (rng() % 4)
            for (uint8_t& c : p.text[r])
                c = uint8_t(rng() % 128);
    if (rng() % 2)
        for (int& l : p.links)
            l = 0x100 * int(1 + rng() % 8) + 0x10 * int(rng() % 10) + int(rng() % 10);
    p.subtitle = rng() % 5 == 0;
    p.newsflash = rng() % 7 == 0;
    p.suppressHeader = rng() % 6 == 0;
    p.inhibitDisplay = rng() % 9 == 0;
    return p;
}

int main()
{
    TeletextSet set;
    for (int n : { 0x100, 0x101, 0x199, 0x250, 0x333, 0x500, 0x777, 0x800, 0x888, 0x899 })
        set.pages.push_back(randomPage(n, 0));
    for (int s = 1; s <= 5; s++)
        set.pages.push_back(randomPage(0x400, s));
    set.pages.push_back(randomPage(0x401, 12));
    set.pages.push_back(randomPage(0x401, 79));
    auto feed = std::make_shared<TeletextFeed>();
    feed->set(set);

    bool pass = true;
    for (double errors : { 0.0, 1e-4, 1e-3 }) {
        TeletextCarousel carousel(feed);
        TeletextDecoder decoder;
        std::bernoulli_distribution wrong(errors);
        for (int k = 0; k < 25 * 120; k++) { // two minutes
            auto data = dvbTeletextPayload(carousel, k * 0.04, 7);
            for (size_t i = 1; errors > 0 && i < data.size(); i++)
                if ((i - 1) % 46 >= 4)
                    for (int b = 0; b < 8; b++)
                        data[i] ^= uint8_t(wrong(rng) << b);
            std::vector<TeletextDecoder::Packet> packets;
            dvbTeletextPackets(data.data(), data.size(), packets);
            for (const auto& p : packets)
                decoder.packet(p);
        }
        int same = 0, characters = 0;
        for (const TeletextPage& p : set.pages) {
            TeletextPage got;
            if (!decoder.page(p.number, p.subpage, got))
                continue;
            for (size_t r = 1; r < p.text.size(); r++)
                for (size_t c = 0; c < p.text[r].size(); c++)
                    characters += p.text[r][c] != got.text[r][c];
            got.text = p.text;
            same += got.sameContent(p);
        }
        size_t stored = 0;
        for (int n : decoder.pages())
            stored += decoder.subpages(n).size();
        std::printf("bit errors %g: %d of %zu pages, %zu stored, %d wrong characters\n", errors, same,
                    set.pages.size(), stored, characters);
        pass = pass && size_t(same) == set.pages.size() && stored == size_t(same) && (errors > 0 || characters == 0) &&
               characters < 20;
    }

    TeletextDecoder decoder;
    static const uint8_t hamming[16] = { 0x15, 0x02, 0x49, 0x5E, 0x64, 0x73, 0x38, 0x2F,
                                         0xD0, 0xC7, 0x8C, 0x9B, 0xA1, 0xB6, 0xFD, 0xEA };
    for (int i = 0; i < 500000; i++) {
        TeletextDecoder::Packet p;
        for (size_t k = 0; k < p.size(); k++)
            p[k] = k < 10 && i % 2 ? hamming[rng() % 16] : uint8_t(rng());
        decoder.packet(p);
        std::vector<uint8_t> data(rng() % 200);
        std::generate(data.begin(), data.end(), [] { return uint8_t(rng()); });
        if (!data.empty())
            data[0] = 0x10;
        std::vector<TeletextDecoder::Packet> packets;
        dvbTeletextPackets(data.data(), data.size(), packets);
    }
    std::printf("%s\n", pass ? "PASS" : "FAIL");
    return pass ? 0 : 1;
}
