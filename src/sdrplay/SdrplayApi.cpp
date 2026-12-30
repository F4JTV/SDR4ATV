// SPDX-License-Identifier: GPL-3.0-or-later
#include "SdrplayApi.h"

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

#include <mutex>

namespace sdr4atv {

namespace {

void* openLibrary()
{
#if defined(_WIN32)
    // where the installer of SDRplay says that it is, else its usual folder
    for (const wchar_t* key : { L"SOFTWARE\\SDRplay\\Service\\API", L"SOFTWARE\\WOW6432Node\\SDRplay\\Service\\API" }) {
        wchar_t folder[MAX_PATH] = {};
        DWORD size = sizeof(folder);
        if (::RegGetValueW(HKEY_LOCAL_MACHINE, key, L"Install_Dir", RRF_RT_REG_SZ, nullptr, folder, &size) == ERROR_SUCCESS)
            if (HMODULE h = ::LoadLibraryW((std::wstring(folder) + L"\\x64\\sdrplay_api.dll").c_str()))
                return reinterpret_cast<void*>(h);
    }
    return reinterpret_cast<void*>(::LoadLibraryW(L"C:\\Program Files\\SDRplay\\API\\x64\\sdrplay_api.dll"));
#else
    for (const char* n : { "libsdrplay_api.so.3", "/usr/local/lib/libsdrplay_api.so.3", "libsdrplay_api.so" })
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

struct Session {
    SdrplayApi api{};
    void* library = nullptr;
    bool complete = false, open = false;

    void load()
    {
        library = openLibrary();
        if (!library)
            return;
        complete = true;
#define SDR4ATV_RSP_LOAD(f)                                                              \
    api.f = reinterpret_cast<decltype(api.f)>(symbol(library, "sdrplay_api_" #f));     \
    complete = complete && api.f
        SDR4ATV_RSP_LOAD(Open);
        SDR4ATV_RSP_LOAD(Close);
        SDR4ATV_RSP_LOAD(ApiVersion);
        SDR4ATV_RSP_LOAD(LockDeviceApi);
        SDR4ATV_RSP_LOAD(UnlockDeviceApi);
        SDR4ATV_RSP_LOAD(GetDevices);
        SDR4ATV_RSP_LOAD(SelectDevice);
        SDR4ATV_RSP_LOAD(ReleaseDevice);
        SDR4ATV_RSP_LOAD(GetErrorString);
        SDR4ATV_RSP_LOAD(GetDeviceParams);
        SDR4ATV_RSP_LOAD(Init);
        SDR4ATV_RSP_LOAD(Uninit);
        SDR4ATV_RSP_LOAD(Update);
#undef SDR4ATV_RSP_LOAD
    }
    ~Session()
    {
        if (open)
            api.Close();
    }
};

} // namespace

const SdrplayApi* SdrplayApi::get(std::string* error)
{
    static std::mutex mutex;
    static Session s;
    std::lock_guard<std::mutex> lk(mutex);
    // looked for again each time: it may have been installed since
    if (!s.library)
        s.load();
    const char* problem = nullptr;
    if (!s.library)
        problem = "The SDRplay receivers need the SDRplay API, which is free to download: see sdrplay.com";
    else if (!s.complete)
        problem = "This version of the SDRplay API is too old for SDR4ATV";
    else if (!s.open) {
        float version = 0.0f;
        if (s.api.Open() != 0) {
            problem = "The SDRplay service does not answer: restart it, or the computer";
        } else if (s.api.ApiVersion(&version) != 0 || version < 3.065f || version >= 4.0f) {
            s.api.Close();
            problem = "This version of the SDRplay API is too old for SDR4ATV";
        } else {
            s.api.version = version;
            s.open = true;
        }
    }
    if (problem && error)
        *error = problem;
    return problem ? nullptr : &s.api;
}

} // namespace sdr4atv
