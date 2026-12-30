// SPDX-License-Identifier: GPL-3.0-or-later
#include "TsInspector.h"

#include <algorithm>
#include <cstring>

namespace sdr4atv {

namespace {

uint32_t crc32(const uint8_t* p, size_t n)
{
    static const auto table = [] {
        std::vector<uint32_t> t(256);
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i << 24;
            for (int b = 0; b < 8; b++)
                c = (c << 1) ^ (c & 0x80000000u ? 0x04C11DB7u : 0u);
            t[i] = c;
        }
        return t;
    }();
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++)
        c = (c << 8) ^ table[((c >> 24) ^ p[i]) & 0xFF];
    return c;
}

int be16(const uint8_t* p) { return p[0] << 8 | p[1]; }
int pid13(const uint8_t* p) { return be16(p) & 0x1FFF; }
int len12(const uint8_t* p) { return be16(p) & 0x0FFF; }

void appendUtf8(std::string& out, uint32_t c)
{
    if (c < 0x80) {
        out += char(c);
    } else if (c < 0x800) {
        out += char(0xC0 | (c >> 6));
        out += char(0x80 | (c & 0x3F));
    } else {
        out += char(0xE0 | (c >> 12));
        out += char(0x80 | ((c >> 6) & 0x3F));
        out += char(0x80 | (c & 0x3F));
    }
}

// Accented letters of ISO/IEC 6937: accent (0xC1..0xCF), then the letter
uint32_t accented(uint8_t accent, uint8_t letter)
{
    struct Row {
        uint8_t accent;
        const char* letters;
        uint16_t codes[16];
    };
    static const Row rows[] = {
        { 0xC1, "AEIOUaeiou", { 0xC0, 0xC8, 0xCC, 0xD2, 0xD9, 0xE0, 0xE8, 0xEC, 0xF2, 0xF9 } },
        { 0xC2, "AEIOUYaeiouyCc", { 0xC1, 0xC9, 0xCD, 0xD3, 0xDA, 0xDD, 0xE1, 0xE9, 0xED, 0xF3, 0xFA, 0xFD, 0x106, 0x107 } },
        { 0xC3, "AEIOUaeiou", { 0xC2, 0xCA, 0xCE, 0xD4, 0xDB, 0xE2, 0xEA, 0xEE, 0xF4, 0xFB } },
        { 0xC4, "ANOano", { 0xC3, 0xD1, 0xD5, 0xE3, 0xF1, 0xF5 } },
        { 0xC8, "AEIOUaeiouy", { 0xC4, 0xCB, 0xCF, 0xD6, 0xDC, 0xE4, 0xEB, 0xEF, 0xF6, 0xFC, 0xFF } },
        { 0xCA, "Aa", { 0xC5, 0xE5 } },
        { 0xCB, "CcSs", { 0xC7, 0xE7, 0x15E, 0x15F } },
        { 0xCF, "CcSsZz", { 0x10C, 0x10D, 0x160, 0x161, 0x17D, 0x17E } },
    };
    for (const Row& r : rows)
        if (r.accent == accent)
            if (const char* at = letter ? std::strchr(r.letters, letter) : nullptr)
                return r.codes[at - r.letters];
    return letter;
}

const char* streamCodec(int type)
{
    switch (type) {
    case 0x01: return "MPEG-1";
    case 0x02: return "MPEG-2";
    case 0x03: return "MP2";
    case 0x04: return "MP2";
    case 0x0F: return "AAC";
    case 0x10: return "MPEG-4";
    case 0x11: return "AAC (LATM)";
    case 0x1B: return "H.264";
    case 0x24: return "HEVC";
    case 0x33: return "VVC";
    case 0x81: return "AC-3";
    case 0x87: return "E-AC-3";
    default: return "";
    }
}

TsStreamInfo::Kind streamKind(int type)
{
    switch (type) {
    case 0x01: case 0x02: case 0x10: case 0x1B: case 0x24: case 0x33:
        return TsStreamInfo::Kind::Video;
    case 0x03: case 0x04: case 0x0F: case 0x11: case 0x81: case 0x87:
        return TsStreamInfo::Kind::Audio;
    default:
        return TsStreamInfo::Kind::Other;
    }
}

} // namespace

std::string TsInspector::text(const uint8_t* p, size_t n)
{
    std::string out;
    if (n == 0)
        return out;
    enum { Iso6937, Latin1, Utf8 } table = Iso6937;
    if (p[0] < 0x20) { // selects the character table
        const uint8_t t = p[0];
        const size_t skip = t == 0x10 ? 3 : t == 0x1F ? 2 : 1;
        table = t == 0x15 ? Utf8 : Latin1;
        p += std::min(skip, n);
        n -= std::min(skip, n);
    }
    for (size_t i = 0; i < n; i++) {
        const uint8_t c = p[i];
        if (table == Utf8) {
            if (c >= 0x20)
                out += char(c);
        } else if (c < 0x20 || (c >= 0x7F && c < 0xA0)) {
            if (c == 0x8A)
                out += ' '; // new line
        } else if (table == Latin1) {
            appendUtf8(out, c);
        } else if (c >= 0xC1 && c <= 0xCF && i + 1 < n) {
            appendUtf8(out, accented(c, p[++i]));
        } else if (c == 0xA4) {
            appendUtf8(out, 0x20AC); // euro sign (EN 300 468)
        } else {
            appendUtf8(out, c);
        }
    }
    return out;
}

void TsInspector::reset()
{
    m_programs.clear();
    m_names.clear();
    m_sections.clear();
    m_counter.clear();
    m_patVersion = -1;
    m_counters = {};
    m_inOrder = 0;
    m_changes++;
}

TsProgram* TsInspector::byPmtPid(int pid)
{
    for (auto& p : m_programs)
        if (p.pmtPid == pid)
            return &p;
    return nullptr;
}

void TsInspector::packet(const uint8_t* p)
{
    if (p[0] != 0x47)
        return;
    m_counters.packets++;
    if (p[1] & 0x80) {
        m_counters.errored += m_inOrder >= kSettled;
        return;
    }
    const int pid = pid13(p + 1);
    if (pid == 0x1FFF) {
        m_counters.nullPackets++;
        return;
    }
    const bool hasPayload = p[3] & 0x10, hasField = p[3] & 0x20;
    size_t at = 4;
    bool flagged = false; // announced discontinuity
    if (hasField) {
        flagged = p[4] > 0 && (p[5] & 0x80);
        at += size_t(p[4]) + 1;
    }
    if (hasPayload) {
        const int cc = p[3] & 0x0F;
        const auto it = m_counter.find(pid);
        if (it != m_counter.end() && !flagged && cc != ((it->second + 1) & 0x0F) && cc != it->second) {
            // The very first blocks of a reception can be isolated ones
            if (m_inOrder >= kSettled)
                m_counters.discontinuities++;
            else
                m_inOrder = 0;
            m_sections[pid].active = false;
        } else if (m_inOrder < kSettled) {
            m_inOrder++;
        }
        m_counter[pid] = cc;
    }
    if (hasPayload && at < 188 && (pid == 0x00 || pid == 0x11 || byPmtPid(pid)))
        payload(pid, p + at, 188 - at, p[1] & 0x40);
}

void TsInspector::payload(int pid, const uint8_t* p, size_t n, bool start)
{
    Section& s = m_sections[pid];
    const auto drain = [&] {
        while (s.active && s.data.size() >= 3) {
            if (s.data[0] == 0xFF) { // stuffing up to the end of the packet
                s.active = false;
                s.data.clear();
                return;
            }
            const size_t total = size_t(len12(&s.data[1])) + 3;
            if (s.data.size() < total)
                return;
            const std::vector<uint8_t> whole(s.data.begin(), s.data.begin() + long(total));
            s.data.erase(s.data.begin(), s.data.begin() + long(total));
            if (total >= 12 && crc32(whole.data(), total) == 0)
                section(pid, whole);
        }
    };
    if (start) {
        const size_t pointer = p[0];
        if (pointer + 1 > n) {
            s.active = false;
            return;
        }
        if (s.active) { // end of the previous section
            s.data.insert(s.data.end(), p + 1, p + 1 + pointer);
            drain();
        }
        s.data.assign(p + 1 + pointer, p + n);
        s.active = true;
    } else if (s.active) {
        s.data.insert(s.data.end(), p, p + n);
    }
    drain();
}

void TsInspector::section(int pid, const std::vector<uint8_t>& s)
{
    if (!(s[5] & 1))
        return; // not valid yet
    if (pid == 0x00 && s[0] == 0x00)
        pat(s);
    else if (pid == 0x11 && s[0] == 0x42)
        sdt(s);
    else if (s[0] == 0x02)
        if (TsProgram* p = byPmtPid(pid))
            pmt(*p, s);
}

void TsInspector::pat(const std::vector<uint8_t>& s)
{
    const int version = (s[5] >> 1) & 0x1F;
    if (version == m_patVersion && s[6] == 0 && s[7] == 0 && !m_programs.empty()) {
        // the same table again, unless another transmission took its place
        size_t i = 8, k = 0;
        bool same = true;
        for (; i + 4 <= s.size() - 4; i += 4)
            if (be16(&s[i]) != 0)
                same = same && k < m_programs.size() && m_programs[k].id == be16(&s[i]) &&
                       m_programs[k++].pmtPid == pid13(&s[i + 2]);
        if (same && k == m_programs.size())
            return;
    }
    m_patVersion = version;
    if (s[6] == 0)
        m_programs.clear();
    for (size_t i = 8; i + 4 <= s.size() - 4; i += 4) {
        const int id = be16(&s[i]);
        if (id == 0)
            continue; // network information
        TsProgram p;
        p.id = id;
        p.pmtPid = pid13(&s[i + 2]);
        const auto n = m_names.find(id);
        if (n != m_names.end()) {
            p.name = n->second.first;
            p.provider = n->second.second;
        }
        m_programs.push_back(p);
    }
    m_changes++;
}

void TsInspector::pmt(TsProgram& program, const std::vector<uint8_t>& s)
{
    const int version = (s[5] >> 1) & 0x1F;
    if (be16(&s[3]) != program.id)
        return;
    std::vector<TsStreamInfo> streams;
    const size_t end = s.size() - 4;
    size_t i = 12 + size_t(len12(&s[10]));
    while (i + 5 <= end) {
        TsStreamInfo e;
        e.type = s[i];
        e.pid = pid13(&s[i + 1]);
        e.kind = streamKind(e.type);
        e.codec = streamCodec(e.type);
        size_t d = i + 5;
        const size_t stop = std::min(end, d + size_t(len12(&s[i + 3])));
        while (d + 2 <= stop) {
            const uint8_t tag = s[d];
            const size_t n = s[d + 1];
            const uint8_t* b = &s[d] + 2;
            if (d + 2 + n > stop)
                break;
            if (tag == 0x0A && n >= 3) {
                e.language.assign(reinterpret_cast<const char*>(b), 3);
            } else if (e.type == 0x06 && tag == 0x6A) {
                e.kind = TsStreamInfo::Kind::Audio;
                e.codec = "AC-3";
            } else if (e.type == 0x06 && tag == 0x7A) {
                e.kind = TsStreamInfo::Kind::Audio;
                e.codec = "E-AC-3";
            } else if (e.type == 0x06 && tag == 0x05 && n >= 4 && std::memcmp(b, "Opus", 4) == 0) {
                e.kind = TsStreamInfo::Kind::Audio;
                e.codec = "Opus";
            } else if (e.type == 0x06 && tag == 0x56) {
                e.kind = TsStreamInfo::Kind::Teletext;
                e.codec = "Teletext";
                for (size_t k = 0; k + 5 <= n; k += 5) {
                    const int magazine = b[k + 3] & 7, kind = b[k + 3] >> 3;
                    const int page = (magazine ? magazine : 8) * 100 + (b[k + 4] >> 4) * 10 + (b[k + 4] & 15);
                    if (k == 0)
                        e.language.assign(reinterpret_cast<const char*>(b), 3);
                    if (kind == 2 || kind == 5)
                        e.subtitlePages.push_back(page);
                    else if (e.teletextPage == 0)
                        e.teletextPage = page;
                }
            }
            d += 2 + n;
        }
        streams.push_back(e);
        i = i + 5 + size_t(len12(&s[i + 3]));
    }
    const int pcr = pid13(&s[8]);
    const bool same = program.known && program.version == version && program.pcrPid == pcr &&
                      program.streams.size() == streams.size() &&
                      std::equal(streams.begin(), streams.end(), program.streams.begin(),
                                 [](const TsStreamInfo& a, const TsStreamInfo& b) { return a.pid == b.pid && a.type == b.type; });
    if (same)
        return;
    program.version = version;
    program.pcrPid = pcr;
    program.streams = std::move(streams);
    program.known = true;
    m_changes++;
}

void TsInspector::sdt(const std::vector<uint8_t>& s)
{
    const size_t end = s.size() - 4;
    size_t i = 11;
    while (i + 5 <= end) {
        const int id = be16(&s[i]);
        size_t d = i + 5;
        const size_t stop = std::min(end, d + size_t(len12(&s[i + 3])));
        while (d + 2 <= stop && d + 2 + s[d + 1] <= stop) {
            const size_t n = s[d + 1];
            if (s[d] == 0x48 && n >= 3) { // service descriptor
                const uint8_t* b = &s[d] + 2;
                const size_t np = b[1];
                if (3 + np <= n) {
                    const std::string provider = text(b + 2, np);
                    const size_t ns = std::min<size_t>(b[2 + np], n - 3 - np);
                    const std::string name = text(b + 3 + np, ns);
                    auto& known = m_names[id];
                    if (known.first != name || known.second != provider) {
                        known = { name, provider };
                        for (auto& p : m_programs)
                            if (p.id == id) {
                                p.name = name;
                                p.provider = provider;
                            }
                        m_changes++;
                    }
                }
            }
            d += 2 + n;
        }
        i = stop;
        if (stop == end)
            break;
    }
}

} // namespace sdr4atv
