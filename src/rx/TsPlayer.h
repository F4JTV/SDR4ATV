// SPDX-License-Identifier: GPL-3.0-or-later
//
// Shows what is received. Transport stream: takes the packets of one programme,
// decodes its picture and its sound (FFmpeg), plays the sound and delivers the
// pictures at the time they are due.
//
// Received streams are cut, late and wrong at times. There is no demultiplexer
// that wants to see the whole beginning first: the packets of each stream go
// straight to its decoder, so the picture comes with the first complete one.
//
// Analogue television comes as pictures, sound and teletext, with the clock of
// the samples in the place of the one of the programme.
#pragma once

#include "../demod/Demodulator.h"
#include "../media/PreviewPicture.h"
#include "../teletext/TeletextDecoder.h"
#include "AudioOutput.h"
#include "TsInspector.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace sdr4atv {

struct PlayerStats {
    std::string video; // "H.264 720x576 25p"
    std::string audio; // "AAC 48 kHz stereo"
    int width = 0, height = 0;
    double fps = 0.0;
    uint64_t pictures = 0;     // decoded
    uint64_t videoErrors = 0;  // damaged pictures
    uint64_t soundGaps = 0;
    double delay = 0.0;        // s of sound in reserve
    double level = 0.0;        // sound level, 0..1
    std::string audioError;
};

class TsPlayer
{
public:
    TsPlayer();
    ~TsPlayer();

    void start(const std::string& audioDevice);
    void stop();
    // From the receiver thread; never blocks. The oldest packets are dropped
    // when the decoder cannot follow.
    void push(const uint8_t* packets, size_t count);
    // Analogue: the same, once a programme with 'analogue' is selected
    void clock(double time);
    void picture(AnaloguePicture&& p);
    void sound(const float* mono, size_t n, double time, double carrierHz);
    void teletextLine(const TeletextDecoder::Packet& p, double time);
    // Another programme of the multiplex. program.known must be true.
    void select(const TsProgram& program);
    void clear(); // the signal is gone, or another one: forget everything

    void setVolume(double v) { m_audio.setVolume(v); }
    void setMuted(bool m) { m_audio.setMuted(m); }

    // Pages received, at the pace of the picture
    TeletextDecoder& teletext() { return m_teletext; }
    // The newest picture that is due, if any since the last call
    bool takePicture(PreviewPicture& out);
    PlayerStats stats() const;

private:
    struct Decoder;
    struct Item {
        std::vector<uint8_t> packets;
        enum class Kind { Packets, Clock, Picture, Sound, Teletext } kind = Kind::Packets;
        double time = 0.0;
        AnaloguePicture picture;
        std::vector<float> sound; // mono, 48 kHz
        double carrierHz = 0.0;   // of the sound
        TeletextDecoder::Packet line{};
    };
    void push(Item&& item, size_t size);
    void analogue(Item& item);
    void run();
    void packet(const uint8_t* p);
    void flushPes(Decoder& d);
    void decode(Decoder& d, const uint8_t* data, size_t n, int64_t pts, int64_t dts);
    void videoFrame(Decoder& d);
    void audioFrame(Decoder& d);
    void applySelection();
    void teletextPacket(const uint8_t* p);
    void teletextBlock();
    void showTeletext(double clock, bool known);
    void programClock(double pcr);
    void checkClock(double time);
    double wantedDelay() const;

    AudioOutput m_audio;
    std::thread m_thread;
    std::atomic<bool> m_stop{ false };
    mutable std::mutex m_mutex;
    std::condition_variable m_wake;
    std::deque<std::pair<Item, size_t>> m_queue;
    size_t m_queued = 0; // packets, or as much work
    std::vector<float> m_soundPart; // until there is enough for one item
    double m_soundPartTime = 0.0;
    bool m_newSelection = false, m_clear = false;
    TsProgram m_program;

    std::unique_ptr<Decoder> m_video, m_sound; // player thread

    // Clock of the programme (PCR) as it arrives, player thread. Its advance on
    // the clock of the computer goes up and down with the bursts of the receiver.
    struct Clock {
        bool known = false, unusable = false;
        double now = 0.0;                        // last value, s
        double high[2] = {}, low[2] = {};        // advance: the last seconds, and those before
        double since = 0.0;                      // when high[0] and low[0] began
        double late = -10.0;                     // the most that something came after its time
        int strange = 0;                         // time stamps in a row that are far from it
        double highest() const { return std::max(high[0], high[1]); }
        double lowest() const { return std::min(low[0], low[1]); }
    } m_clock;
    int m_pcrPid = -1;

    mutable std::mutex m_pictureMutex;
    std::deque<PreviewPicture> m_pictures;
    bool m_firstShown = false;
    bool m_anchored = false;    // picture without sound: programme time - clock
    double m_anchor = 0.0;
    bool m_timed = false;       // m_due is known: from the clock of the programme
    double m_due = 0.0;         // programme time to show - clock
    PlayerStats m_stats;        // m_pictureMutex
    bool m_cleanPicture = false; // same

    int m_textPid = -1; // player thread
    int m_textCounter = -1;
    std::vector<uint8_t> m_textPes;
    struct TextBlock {
        double time; // -1: at once
        std::vector<TeletextDecoder::Packet> packets;
    };
    std::deque<TextBlock> m_textBlocks; // m_pictureMutex
    TeletextDecoder m_teletext;
};

} // namespace sdr4atv
