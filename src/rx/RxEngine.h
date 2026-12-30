// SPDX-License-Identifier: GPL-3.0-or-later
//
// Owns the whole receive chain:
//   radio (or IQ recording) -> ring -> receiver -> transport stream
//     -> programme list, picture and sound, .ts recording, UDP
// Analogue television goes from the receiver straight to the picture and the
// sound; a transport stream is made of it for the recording and for UDP.
#pragma once

#include "../pluto/PlutoTarget.h"
#include "../radio/IqFileSource.h"
#include "../radio/SampleRing.h"
#include "../radio/RadioSource.h"
#include "../demod/Demodulator.h"
#include "AnalogueEncoder.h"
#include "TsInspector.h"
#include "TsPlayer.h"
#include "UdpOutput.h"

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace sdr4atv {

enum class RxRadio { HackRf = 0, Pluto = 1, Lime = 2, RtlSdr = 3, IqFile = 4, Airspy = 5, HydraSdr = 6, Sdrplay = 7, Fobos = 8, BladeRf = 9 };

struct RxConfig {
    RxRadio radio = RxRadio::RtlSdr;
    std::string serial;      // HackRF, LimeSDR, bladeRF and the receivers; empty = first one
    PlutoTarget pluto;
    int limeAntenna = 255;   // LMS_PATH_*, 255 = automatic
    int input = 0;           // HydraSDR: ANT, CABLE1, CABLE2; SDRplay: A (tuner 1), B (tuner 2), C
    bool notches = false;    // SDRplay: filters against FM and DAB broadcasters
    double ppm = 0.0;        // error of the reference oscillator
    double gainDb = 0.0, gain2Db = 0.0;
    bool amp = false, agc = false, biasTee = false;
    std::string filePath;    // IQ recording
    double fileRate = 0.0;
    bool fileLoop = true;

    double frequencyHz = 0.0; // of the signal, at the input of the radio
    double spanHz = 0.0;      // sample rate wanted, 0 = automatic
    DemodConfig demod;
    std::string audioDevice;
};

struct RxStats {
    bool running = false;
    std::string state;
    std::string error;       // why it stopped by itself
    std::string notice;
    double sampleRate = 0.0;
    double centreHz = 0.0;   // of the samples, at the input of the radio
    double signalHz = 0.0;   // where the receiver looks
    double levelDb = -120.0; // of the samples, dB below full scale
    double clip = 0.0;       // share of samples at full scale
    uint64_t dropped = 0;    // samples the computer or the link lost
    DemodStats demod;
    TsCounters ts;
    std::vector<TsProgram> programs;
    int programId = 0;       // the one being shown
    PlayerStats player;
    std::string recordingPath, iqPath;
    uint64_t recordedBytes = 0, iqBytes = 0;
    bool udp = false;
};

class RxEngine
{
public:
    RxEngine();
    ~RxEngine();

    bool start(const RxConfig& config, std::string& error);
    void stop();
    bool running() const { return m_running; }

    // While receiving
    void setSignal(double hz); // retunes the radio only when needed
    void setGain(double db, double db2);
    void setAmp(bool on);
    void setAgc(bool on);
    void setDemod(const DemodConfig& config);
    void selectProgram(int id); // 0 = the first one with a picture
    void setVolume(double v) { m_player.setVolume(v); }
    void setMuted(bool m) { m_player.setMuted(m); }

    bool startRecording(const std::string& path, std::string& error);
    void stopRecording();
    bool startIqRecording(const std::string& path, std::string& error);
    void stopIqRecording();
    bool startUdp(const std::string& hostPort, std::string& error);
    void stopUdp();

    RxStats stats();
    // Spectrum of the samples, dB, lowest frequency first. False: nothing new.
    bool spectrum(std::vector<float>& bins);
    TeletextDecoder& teletext() { return m_player.teletext(); }
    bool takePicture(PreviewPicture& out) { return m_player.takePicture(out); }

    // The sample rate and the centre frequency for a signal
    struct Plan {
        double rate, centreHz;
    };
    static Plan plan(const RxRadioCaps& caps, double signalHz, const DemodConfig& demod, double spanHz);
    // Analogue: what this sample rate leaves of the transmission; the picture
    // is always there, at worst without its details
    struct AnalogueReach {
        bool sound, colour;
    };
    static AnalogueReach analogueReach(const RxRadioCaps& caps, const DemodConfig& demod, double rate);
    static const RxRadioCaps& caps(RxRadio radio, bool network);
    // Centre frequency in the name of a recording ("..._749250000Hz_..."), 0 = none
    static double frequencyInName(const std::string& path);

private:
    void run();
    void makeDemod(RxMode mode);
    void packets(const uint8_t* p, size_t n);
    void output(const uint8_t* p, size_t n); // recording and UDP; m_tsMutex held
    void updateEncoder();
    void forgetSignal();
    void chooseProgram(); // m_tsMutex held
    void analyse(const std::complex<float>* x, size_t n, double rate);
    void setState(const std::string& s);
    double tuned(double hz) const; // with the oscillator error

    RxConfig m_config;
    std::unique_ptr<RadioSource> m_source;
    std::unique_ptr<SampleRing> m_ring;
    std::unique_ptr<Demodulator> m_demod;
    std::thread m_thread;
    std::atomic<bool> m_stop{ false }, m_running{ false };
    std::atomic<bool> m_open{ false }; // m_source and m_ring are in use

    mutable std::mutex m_mutex; // the wishes of the user, and the figures
    double m_signalHz = 0.0, m_centreHz = 0.0;
    bool m_retune = false, m_newDemod = false, m_newGain = false;
    std::string m_state, m_error;
    DemodStats m_demodStats;
    std::vector<float> m_spectrum;
    bool m_newSpectrum = false;
    IqWavWriter m_iq;
    std::string m_iqPath;

    std::mutex m_tsMutex;
    TsInspector m_inspector;
    uint64_t m_seenChanges = 0;
    int m_wantedProgram = 0;
    TsProgram m_shown;
    File m_ts;
    std::string m_tsPath;
    uint64_t m_tsBytes = 0;
    UdpOutput m_udp;
    bool m_analogue = false;
    std::mutex m_encoderMutex; // after m_tsMutex, never before
    std::unique_ptr<AnalogueEncoder> m_encoder;
    TsPlayer m_player;

    std::atomic<double> m_level{ -120.0 }, m_clip{ 0.0 };
    std::vector<float> m_acc;
    int m_accCount = 0;
    double m_lastSpectrum = 0.0;
};

} // namespace sdr4atv
