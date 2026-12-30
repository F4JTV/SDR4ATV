// SPDX-License-Identifier: GPL-3.0-or-later
//
// A radio that delivers received samples: HackRF (hackrf/), RTL-SDR (rtlsdr/),
// Airspy and HydraSDR (airspy/), SDRplay (sdrplay/), Fobos SDR (fobos/), bladeRF
// (bladerf/), Pluto and Pluto+ (pluto/), LimeSDR (lime/), or an IQ recording
// (radio/).
#pragma once

#include <atomic>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace sdr4atv {

struct RxRadioConfig {
    double frequencyHz = 0.0;  // centre of the samples
    double sampleRate = 0.0;   // wanted; see RadioSource::sampleRate()
    double filterHz = 0.0;     // analogue filter bandwidth wanted, 0 = the sample rate
    double gainDb = 0.0;       // main gain (HackRF: LNA 0..40; Airspy, HydraSDR: step 0..21)
    double gain2Db = 0.0;      // HackRF: baseband gain (VGA) 0..62; Airspy, HydraSDR: 1 = for sensitivity
    bool amp = false;          // HackRF: RF amplifier
    bool agc = false;          // RTL-SDR, Pluto: automatic gain
    bool biasTee = false;      // DC on the antenna connector (not Pluto, LimeSDR)
};

class RadioSource
{
public:
    using Samples = std::function<void(const std::complex<float>* x, size_t n)>;

    virtual ~RadioSource() = default;

    // May block (USB and network exchanges). 'abort' ends the wait early.
    virtual bool open(const RxRadioConfig& config, const std::atomic<bool>& abort, std::string& error) = 0;
    // 'handler' runs on the thread of the radio and must not block for long
    virtual bool startRx(Samples handler, std::string& error) = 0;
    virtual void stopRx() = 0;
    virtual void close() = 0;

    // The rate in use. It can differ from the wanted one, and change while
    // receiving when the same radio starts to transmit (Pluto, LimeSDR).
    virtual double sampleRate() const = 0;

    // While receiving
    virtual bool setFrequency(double hz) = 0;
    virtual void setGain(double db, double db2) = 0;
    virtual void setAmp(bool) {}
    virtual void setAgc(bool) {}

    virtual bool streaming() const = 0;
    virtual uint64_t overruns() const = 0; // samples lost by the radio or its link, in blocks
    // What to tell the user while receiving, or why the radio stopped once
    // streaming() is false. Empty: nothing.
    virtual std::string notice() const { return {}; }
    // An IQ recording: its samples wait for the receiver instead of being lost
    virtual bool isFile() const { return false; }
};

// What a kind of radio can receive
struct RxRadioCaps {
    std::vector<double> rates; // sample rates to choose from, ascending
    double minHz, maxHz;
    double usable;             // flat part of the sample rate
    bool dcSpike;              // tune beside the signal when there is room
};

} // namespace sdr4atv
