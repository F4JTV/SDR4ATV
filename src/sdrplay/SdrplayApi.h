// SPDX-License-Identifier: GPL-3.0-or-later
//
// The part of the hardware API of SDRplay, version 3, that SDR4ATV uses. The
// library is not free software and cannot come with SDR4ATV: it is looked up at
// run time, where its own installer (https://sdrplay.com/hardware-api/) puts
// it, and only the RSP receivers need it. The declarations follow the "SDRplay
// API Specification" 3.15; the layout is the same since 3.07.
#pragma once

#include <string>

namespace sdr4atv {

constexpr unsigned kRspMaxDevices = 16;

// sdrplay_api_DeviceT::hwVer
enum RspModel : unsigned char { Rsp1 = 1, Rsp2 = 2, RspDuo = 3, RspDx = 4, Rsp1B = 6, RspDxR2 = 7, Rsp1A = 255 };

enum RspTuner : int { RspTunerNone = 0, RspTunerA = 1, RspTunerB = 2 };
enum RspDuoMode : int { RspDuoSingleTuner = 1 };

// sdrplay_api_ReasonForUpdateT, and its extension for the RSPdx
enum RspUpdate : unsigned {
    RspUpdateNone = 0,
    RspUpdateGain = 0x00008000,
    RspUpdateFrequency = 0x00020000,
    RspUpdateAgc = 0x01000000,
    RspUpdateOverloadAck = 0x04000000
};

struct RspDevice {
    char serial[64];
    unsigned char model;
    int tuner;             // RSPduo: those that are free, then the one to use
    int duoMode;           // the same
    unsigned char valid;   // since 3.14
    double duoSampleFreq;
    void* handle;
};

struct RspFsFreq {
    double hz;
    unsigned char syncUpdate, reCal;
};
struct RspSyncUpdate {
    unsigned sampleNum, period;
};
struct RspResetFlags {
    unsigned char gain, rf, fs;
};
struct Rsp1aParams {
    unsigned char rfNotch, dabNotch;
};
struct Rsp2Params {
    unsigned char extRefOutput;
};
struct RspDuoParams {
    int extRefOutput;
};
struct RspDxParams {
    unsigned char hdr, biasTee;
    int antenna; // 0 = A, 1 = B, 2 = C
    unsigned char rfNotch, dabNotch;
};
struct RspDevParams {
    double ppm;
    RspFsFreq fs;
    RspSyncUpdate syncUpdate;
    RspResetFlags resetFlags;
    int transferMode; // 0 = isochronous, 1 = bulk
    unsigned samplesPerPacket;
    Rsp1aParams rsp1a;
    Rsp2Params rsp2;
    RspDuoParams duo;
    RspDxParams dx;
};

struct RspGain {
    int reductionDb;        // of the IF, 20..59
    unsigned char lnaState; // 0 = most gain
    unsigned char syncUpdate;
    int minReduction;
    float current, max, min;
};
struct RspRfFreq {
    double hz;
    unsigned char syncUpdate;
};
struct RspDcOffsetTuner {
    unsigned char dcCal, speedUp;
    int trackTime, refreshRateTime;
};
struct RspTunerParams {
    int bandwidthKHz; // 200, 300, 600, 1536, 5000, 6000, 7000, 8000
    int ifKHz;        // 0, 450, 1620, 2048
    int loMode;
    RspGain gain;
    RspRfFreq rf;
    RspDcOffsetTuner dcOffset;
};
struct RspDcOffset {
    unsigned char dc, iq;
};
struct RspDecimation {
    unsigned char enable, factor, wideBand;
};
struct RspAgc {
    int mode; // 0 = off, 1 = 100 Hz, 2 = 50 Hz, 3 = 5 Hz
    int setPointDbfs;
    unsigned short attackMs, decayMs, decayDelayMs, decayThresholdDb;
    int syncUpdate;
};
struct RspControlParams {
    RspDcOffset dcOffset;
    RspDecimation decimation;
    RspAgc agc;
    int adsbMode;
};
struct Rsp1aTunerParams {
    unsigned char biasTee;
};
struct Rsp2TunerParams {
    unsigned char biasTee;
    int amPort;  // 1 = the Hi-Z port
    int antenna; // 5 = A, 6 = B
    unsigned char rfNotch;
};
struct RspDuoTunerParams {
    unsigned char biasTee;
    int amPort; // 1 = the Hi-Z port of tuner 1
    unsigned char amNotch, rfNotch, dabNotch;
    unsigned char resetSlaveGain, resetSlaveRf;
};
struct RspDxTunerParams {
    int hdrBandwidth;
};
struct RspChannelParams {
    RspTunerParams tuner;
    RspControlParams control;
    Rsp1aTunerParams rsp1a;
    Rsp2TunerParams rsp2;
    RspDuoTunerParams duo;
    RspDxTunerParams dx;
};
struct RspParams {
    RspDevParams* device;
    RspChannelParams* channelA;
    RspChannelParams* channelB;
};

struct RspStreamInfo {
    unsigned firstSample;
    int gainChanged, rfChanged, fsChanged;
    unsigned count;
};
enum RspEvent : int { RspGainChange = 0, RspOverload = 1, RspRemoved = 2, RspDuoModeChange = 3, RspFailure = 4 };
union RspEventParams {
    struct {
        unsigned reductionDb, lnaReductionDb;
        double currentGain;
    } gain;
    int overload; // 0 = detected, 1 = corrected
    int duoMode;
};
using RspStreamCallback = void (*)(short* i, short* q, RspStreamInfo* info, unsigned count, unsigned reset, void* context);
using RspEventCallback = void (*)(int event, int tuner, RspEventParams* params, void* context);
struct RspCallbacks {
    RspStreamCallback streamA, streamB;
    RspEventCallback event;
};

// The functions return 0 when they succeed
struct SdrplayApi {
    float version;
    int (*Open)();
    int (*Close)();
    int (*ApiVersion)(float*);
    int (*LockDeviceApi)();
    int (*UnlockDeviceApi)();
    int (*GetDevices)(RspDevice*, unsigned* found, unsigned max);
    int (*SelectDevice)(RspDevice*);
    int (*ReleaseDevice)(RspDevice*);
    const char* (*GetErrorString)(int);
    int (*GetDeviceParams)(void* handle, RspParams**);
    int (*Init)(void* handle, RspCallbacks*, void* context);
    int (*Uninit)(void* handle);
    int (*Update)(void* handle, int tuner, unsigned reason, unsigned reasonDx);

    // nullptr when the library is not installed, or its service does not run.
    // The session with the service then lasts as long as the program.
    static const SdrplayApi* get(std::string* error = nullptr);
};

} // namespace sdr4atv
