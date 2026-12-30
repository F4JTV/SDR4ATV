// SPDX-License-Identifier: GPL-3.0-or-later
#include "LimeApi.h"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#include <cstdlib>

namespace sdr4atv {

namespace {

void* openLibrary()
{
#if defined(_WIN32)
    return reinterpret_cast<void*>(::LoadLibraryW(L"LimeSuite.dll"));
#else
    // Debian, Ubuntu: liblimesuite23.11-1; built from source, Android: libLimeSuite.so
    static const char* const names[] = { "libLimeSuite.so.23.11-1", "libLimeSuite.so.23.11", "libLimeSuite.so.23.10-1",
                                         "libLimeSuite.so.22.09-1", "libLimeSuite.so" };
    for (const char* n : names)
        if (void* h = ::dlopen(n, RTLD_NOW | RTLD_LOCAL))
            return h;
    return nullptr;
#endif
}

void* symbol(void* library, const char* name)
{
#if defined(_WIN32)
    return reinterpret_cast<void*>(::GetProcAddress(reinterpret_cast<HMODULE>(library), name));
#else
    return ::dlsym(library, name);
#endif
}

struct Loaded {
    LimeApi api{};
    bool found = false, complete = false;

    Loaded()
    {
        void* lib = openLibrary();
        if (!lib)
            return;
        found = complete = true;
#define SDR4ATV_LMS_LOAD(f)                                                      \
    api.f = reinterpret_cast<decltype(api.f)>(symbol(lib, "LMS_" #f));         \
    complete = complete && api.f
        SDR4ATV_LMS_LOAD(GetDeviceList);
        SDR4ATV_LMS_LOAD(Open);
        SDR4ATV_LMS_LOAD(Close);
        SDR4ATV_LMS_LOAD(Init);
        SDR4ATV_LMS_LOAD(EnableChannel);
        SDR4ATV_LMS_LOAD(SetSampleRate);
        SDR4ATV_LMS_LOAD(GetSampleRate);
        SDR4ATV_LMS_LOAD(SetLOFrequency);
        SDR4ATV_LMS_LOAD(GetLOFrequencyRange);
        SDR4ATV_LMS_LOAD(SetAntenna);
        SDR4ATV_LMS_LOAD(SetGaindB);
        SDR4ATV_LMS_LOAD(SetLPFBW);
        SDR4ATV_LMS_LOAD(GetLPFBWRange);
        SDR4ATV_LMS_LOAD(Calibrate);
        SDR4ATV_LMS_LOAD(SetupStream);
        SDR4ATV_LMS_LOAD(DestroyStream);
        SDR4ATV_LMS_LOAD(StartStream);
        SDR4ATV_LMS_LOAD(StopStream);
        SDR4ATV_LMS_LOAD(RecvStream);
        SDR4ATV_LMS_LOAD(SendStream);
        SDR4ATV_LMS_LOAD(GetStreamStatus);
        SDR4ATV_LMS_LOAD(GetLastErrorMessage);
#undef SDR4ATV_LMS_LOAD
#if defined(__ANDROID__)
        api.setUsb = reinterpret_cast<decltype(api.setUsb)>(symbol(lib, "sdr4atv_lime_usb"));
        complete = complete && api.setUsb;
#endif
    }
};

} // namespace

const LimeApi* LimeApi::get(std::string* error)
{
    static const Loaded l;
    if (l.complete)
        return &l.api;
    if (error)
        *error = l.found ? "This version of the LimeSuite library is too old for SDR4ATV"
#if defined(_WIN32)
                         : "The LimeSDR needs the LimeSuite library: put LimeSuite.dll beside sdr4atv.exe (see the README)";
#elif defined(__ANDROID__)
                         : "This SDR4ATV app was built without the LimeSuite library, which the LimeSDR needs";
#else
                         : "The LimeSDR needs the LimeSuite library: install it (Ubuntu, Debian: liblimesuite23.11-1)";
#endif
    return nullptr;
}

} // namespace sdr4atv
