// SPDX-License-Identifier: GPL-3.0-or-later
//
// The functions of LimeSuite (https://github.com/myriadrf/LimeSuite, Lime
// Microsystems, Apache-2.0) that SDR4ATV uses. The library is looked up at run
// time, so SDR4ATV starts without it: only the LimeSDR needs it. The types follow
// lime/LimeSuite.h of version 23.11.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace sdr4atv {

#if defined(_WIN32)
#define SDR4ATV_LMS __cdecl
#else
#define SDR4ATV_LMS
#endif

struct LmsRange {
    double min, max, step;
};
struct LmsStreamMeta {
    uint64_t timestamp;
    bool waitForTimestamp;
    bool flushPartialPacket;
};
struct LmsStream {
    size_t handle;
    bool isTx;
    uint32_t channel;
    uint32_t fifoSize;
    float throughputVsLatency;
    int dataFmt; // 0 = float, 1 = int16, 2 = int12
    int linkFmt; // 0 = default, 1 = 16 bits, 2 = 12 bits
};
struct LmsStreamStatus {
    bool active;
    uint32_t fifoFilledCount, fifoSize, underrun, overrun, droppedPackets;
    double sampleRate, linkRate;
    uint64_t timestamp;
};
using LmsInfo = char[256];

struct LimeApi {
    int(SDR4ATV_LMS* GetDeviceList)(LmsInfo*);
    int(SDR4ATV_LMS* Open)(void**, const char*, void*);
    int(SDR4ATV_LMS* Close)(void*);
    int(SDR4ATV_LMS* Init)(void*);
    int(SDR4ATV_LMS* EnableChannel)(void*, bool, size_t, bool);
    int(SDR4ATV_LMS* SetSampleRate)(void*, double, size_t);
    int(SDR4ATV_LMS* GetSampleRate)(void*, bool, size_t, double*, double*);
    int(SDR4ATV_LMS* SetLOFrequency)(void*, bool, size_t, double);
    int(SDR4ATV_LMS* GetLOFrequencyRange)(void*, bool, LmsRange*);
    int(SDR4ATV_LMS* SetAntenna)(void*, bool, size_t, size_t);
    int(SDR4ATV_LMS* SetGaindB)(void*, bool, size_t, unsigned);
    int(SDR4ATV_LMS* SetLPFBW)(void*, bool, size_t, double);
    int(SDR4ATV_LMS* GetLPFBWRange)(void*, bool, LmsRange*);
    int(SDR4ATV_LMS* Calibrate)(void*, bool, size_t, double, unsigned);
    int(SDR4ATV_LMS* SetupStream)(void*, LmsStream*);
    int(SDR4ATV_LMS* DestroyStream)(void*, LmsStream*);
    int(SDR4ATV_LMS* StartStream)(LmsStream*);
    int(SDR4ATV_LMS* StopStream)(LmsStream*);
    int(SDR4ATV_LMS* RecvStream)(LmsStream*, void*, size_t, LmsStreamMeta*, unsigned);
    int(SDR4ATV_LMS* SendStream)(LmsStream*, const void*, size_t, const LmsStreamMeta*, unsigned);
    int(SDR4ATV_LMS* GetStreamStatus)(LmsStream*, LmsStreamStatus*);
    const char*(SDR4ATV_LMS* GetLastErrorMessage)();
#if defined(__ANDROID__)
    void (*setUsb)(int fd); // packaging/android/limesuite_usb.h
#endif

    // null: the library is not there (error says what to install)
    static const LimeApi* get(std::string* error = nullptr);
    static bool available() { return get() != nullptr; }
};

} // namespace sdr4atv
