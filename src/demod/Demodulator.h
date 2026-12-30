// SPDX-License-Identifier: GPL-3.0-or-later
//
// A television receiver: samples in; a transport stream out or, for analogue
// television, pictures, sound and teletext.
#pragma once

#include <array>
#include <complex>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace sdr4atv {

// Satellite: DVB-S or S2, found by itself. Terrestrial: DVB-T, and DVB-T2 at 1.7 MHz.
// Analogue: PAL, 625 lines
enum class RxMode { Satellite = 0, DvbS = 1, DvbS2 = 2, Terrestrial = 3, Analogue = 4 };

struct DemodConfig {
    RxMode mode = RxMode::Satellite;
    double symbolRate = 0.0; // 0 = found from the spectrum
    double widthHz = 0.0;    // terrestrial: width of the channel, 0 = found from the spectrum
    double rollOff = 0.0;    // 0 = automatic
    int plScrambling = -1;   // -1 = automatic
    int streamId = -1;       // multistream: ISI, -1 = the first one

    // ---- analogue
    bool am = false;         // vestigial sideband and FM sound (PAL B/G) instead of FM-ATV
    double soundHz = 0.0;    // FM-ATV: subcarrier; AM: distance of the sound from the vision
                             // carrier; 0 = found by itself
    bool mirrored = false;   // a converter has turned the spectrum around

    // What the signal takes in the spectrum, 0 = not known beforehand
    double occupiedHz() const;
};

// Widths of the channels of DVB-T and DVB-T2 (1.7 MHz)
constexpr double kT2Width = 1.7e6;
double terrestrialRate(double widthHz);     // samples per second of the modulation
double terrestrialOccupied(double widthHz); // the carriers, without the guard band

// Around the frequency of an analogue transmission (FM-ATV: the middle; AM: the
// vision carrier): what it takes in the spectrum
constexpr double kFmAtvWidth = 16e6;                       // picture and sound, 8 MHz/V
constexpr double kAmAtvLow = -0.75e6, kAmAtvHigh = 5.75e6; // main sideband and sound carrier

struct DemodStats {
    // the stages of the lock, in this order; analogue: signal, lines, colour,
    // fields, sound, pictures
    bool carrier = false, timing = false, phase = false, frame = false, fec = false, stream = false;
    std::string standard;   // "DVB-S2"
    std::string modulation; // "QPSK 2/3"
    std::string details;    // "normal frames, pilots, roll-off 0.35"
    std::string note;       // something particular about the signal
    double symbolRate = 0.0; // satellite
    double widthHz = 0.0;    // terrestrial
    double occupiedHz = 0.0;
    double offsetHz = 0.0;  // of the carrier, from the centre of the samples
    double merDb = 0.0;
    double marginDb = 0.0;  // above the threshold of this modulation
    bool marginKnown = false;
    double ber = -1.0;      // before correction, -1 = not known
    double bitrate = 0.0;   // transport stream, bit/s
    uint64_t blocksGood = 0, blocksBad = 0;
    uint64_t cuts = 0; // DVB-S2: times a piece of the signal was missing
    double secondsLocked = 0.0;
    double soundHz = 0.0;   // analogue: where the sound was found
    uint64_t lost = 0;      // analogue: samples left out, this computer is too slow
    std::vector<std::complex<float>> points; // recent symbols
    struct Carrier {
        double offsetHz, symbolRate, snrDb; // terrestrial: the width instead of the symbol rate
        bool selected;
    };
    std::vector<Carrier> carriers; // everything seen in the spectrum
};

// What an analogue receiver delivers, on a thread of its own. Times: of the
// samples, s.
struct AnaloguePicture {
    int width = 0, height = 0; // square pixels
    std::vector<uint32_t> pixels; // 0xFFRRGGBB
    double time = 0.0;
};
struct AnalogueOutput {
    static constexpr int kSoundRate = 48000;
    std::function<void(double time)> clock; // what has been received, every now and then
    std::function<void(AnaloguePicture&& picture)> picture;
    std::function<void(const float* mono, size_t n, double time, double carrierHz)> sound;
    std::function<void(const std::array<uint8_t, 42>& packet, double time)> teletext;
};

class Demodulator
{
public:
    using Packets = std::function<void(const uint8_t* packets, size_t count)>; // on a thread of the receiver

    virtual ~Demodulator() = default;
    virtual void configure(double sampleRate, const DemodConfig& config) = 0;
    virtual void setPackets(Packets handler) = 0;
    virtual void setAnalogueOutput(AnalogueOutput) {}
    // Where the wanted signal is, from the centre of the samples
    virtual void select(double offsetHz) = 0;
    virtual void reset() = 0; // another signal
    virtual void feed(const std::complex<float>* x, size_t n) = 0;
    virtual void setBlocking(bool on) = 0; // recordings: wait instead of dropping
    virtual bool stats(DemodStats& out) = 0; // false: nothing new

    static std::unique_ptr<Demodulator> create(RxMode mode);
};

} // namespace sdr4atv
