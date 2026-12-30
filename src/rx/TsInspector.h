// SPDX-License-Identifier: GPL-3.0-or-later
//
// Reads what a received transport stream says about itself: programmes (PAT,
// PMT), their names (SDT), and counts lost packets.
#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace sdr4atv {

struct TsStreamInfo {
    enum class Kind { Video, Audio, Teletext, Other };
    int pid = 0;
    int type = 0; // stream_type
    Kind kind = Kind::Other;
    std::string codec;    // "H.264", "HEVC", "MPEG-2", "AAC"...
    std::string language; // "fra"
    int teletextPage = 0; // start page, 100..899
    std::vector<int> subtitlePages; // of the teletext
};

struct TsProgram {
    int id = 0;
    int pmtPid = -1, pcrPid = -1;
    std::string name, provider; // UTF-8
    bool known = false;         // PMT received
    int version = -1;
    bool analogue = false;      // no stream at all: PAL
    std::vector<TsStreamInfo> streams;

    const TsStreamInfo* first(TsStreamInfo::Kind kind) const
    {
        for (const auto& s : streams)
            if (s.kind == kind)
                return &s;
        return nullptr;
    }
};

struct TsCounters {
    uint64_t packets = 0, nullPackets = 0;
    uint64_t discontinuities = 0; // continuity counter errors
    uint64_t errored = 0;         // transport error indicator set
};

class TsInspector
{
public:
    void reset();
    void packet(const uint8_t* p); // 188 bytes

    // In the order of the PAT. 'changes' grows whenever something is new.
    const std::vector<TsProgram>& programs() const { return m_programs; }
    uint64_t changes() const { return m_changes; }
    const TsCounters& counters() const { return m_counters; }

    // Text of a DVB service information field, to UTF-8
    static std::string text(const uint8_t* p, size_t n);

private:
    struct Section {
        std::vector<uint8_t> data;
        bool active = false;
    };
    void payload(int pid, const uint8_t* p, size_t n, bool start);
    void section(int pid, const std::vector<uint8_t>& s);
    void pat(const std::vector<uint8_t>& s);
    void pmt(TsProgram& program, const std::vector<uint8_t>& s);
    void sdt(const std::vector<uint8_t>& s);
    TsProgram* byPmtPid(int pid);

    std::vector<TsProgram> m_programs;
    std::map<int, std::pair<std::string, std::string>> m_names; // service id -> name, provider
    std::map<int, Section> m_sections;
    std::map<int, int> m_counter; // PID -> last continuity counter
    int m_patVersion = -1;
    uint64_t m_changes = 0;
    TsCounters m_counters;
    static constexpr int kSettled = 100; // packets in order before losses are counted
    int m_inOrder = 0;
};

} // namespace sdr4atv
