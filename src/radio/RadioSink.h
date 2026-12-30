// SPDX-License-Identifier: GPL-3.0-or-later
//
// A radio that transmits the samples of an IqRing: HackRF (hackrf/), Pluto and
// Pluto+ (pluto/), LimeSDR (lime/), bladeRF (bladerf/).
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>

namespace sdr4atv {

class IqRing;

struct RadioConfig {
    uint64_t frequencyHz = 0;  // centre of the transmitted samples
    double sampleRate = 0.0;
    double filterHz = 0.0;     // analogue filter bandwidth wanted (HackRF)
    double occupiedHz = 0.0;   // bandwidth of the signal itself
    double gainDb = 0.0;       // HackRF: TX VGA 0..47, Pluto: -89.75..0, LimeSDR: 0..73,
                               // bladeRF: 0..66
    bool amp = false;          // HackRF only
};

class RadioSink
{
public:
    virtual ~RadioSink() = default;

    // 2: interleaved int8 I/Q, 4: interleaved int16 I/Q (little endian), up to fullScale()
    virtual size_t bytesPerSample() const { return 2; }
    // Full scale of the converter in sample units
    virtual double fullScale() const { return 127.0; }

    // May block (USB and network exchanges). 'abort' ends the wait early.
    virtual bool open(const RadioConfig& config, const std::atomic<bool>& abort, std::string& error) = 0;
    virtual bool startTx(IqRing* ring, std::string& error) = 0;
    virtual void stopTx() = 0;
    virtual void close() = 0;

    // Changes on air; never block
    virtual void setGain(double db) = 0;
    virtual void setAmp(bool) {}

    virtual bool streaming() const = 0;
    virtual uint64_t underruns() const = 0;
    // What to tell the user while transmitting (link too slow...), or why the
    // radio stopped once streaming() is false. Empty: nothing.
    virtual std::string notice() const { return {}; }
};

} // namespace sdr4atv
