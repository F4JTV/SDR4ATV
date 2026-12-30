// SPDX-License-Identifier: GPL-3.0-or-later
#include "BladeRfApi.h"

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
    // beside sdr4atv.exe or in the PATH, else where the installer of Nuand says that it is
    if (HMODULE h = ::LoadLibraryW(L"bladeRF.dll"))
        return reinterpret_cast<void*>(h);
    const auto load = [](const std::wstring& file) {
        // its own folder is also that of pthreadVC2.dll
        return reinterpret_cast<void*>(::LoadLibraryExW(file.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH));
    };
    for (const wchar_t* key : { L"SOFTWARE\\Nuand LLC", L"SOFTWARE\\WOW6432Node\\Nuand LLC" }) {
        wchar_t folder[MAX_PATH] = {};
        DWORD size = sizeof(folder);
        if (::RegGetValueW(HKEY_LOCAL_MACHINE, key, L"Path", RRF_RT_REG_SZ, nullptr, folder, &size) == ERROR_SUCCESS)
            for (const wchar_t* file : { L"\\x64\\bladeRF.dll", L"\\bladeRF.dll" })
                if (void* h = load(std::wstring(folder) + file))
                    return h;
    }
    return load(L"C:\\Program Files\\bladeRF\\x64\\bladeRF.dll");
#else
    for (const char* n : { "libbladeRF.so.2", "/usr/local/lib/libbladeRF.so.2", "libbladeRF.so" })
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

struct Library {
    BladeRfApi api{};
    void* handle = nullptr;
    bool usable = false;

    void load()
    {
        handle = openLibrary();
        if (!handle)
            return;
        usable = true;
#define SDR4ATV_BLADERF_LOAD(f)                                                       \
    api.f = reinterpret_cast<decltype(api.f)>(symbol(handle, "bladerf_" #f));       \
    usable = usable && api.f
        SDR4ATV_BLADERF_LOAD(version);
        SDR4ATV_BLADERF_LOAD(log_set_verbosity);
        SDR4ATV_BLADERF_LOAD(get_device_list);
        SDR4ATV_BLADERF_LOAD(free_device_list);
        SDR4ATV_BLADERF_LOAD(init_devinfo);
        SDR4ATV_BLADERF_LOAD(open_with_devinfo);
        SDR4ATV_BLADERF_LOAD(close);
        SDR4ATV_BLADERF_LOAD(get_devinfo);
        SDR4ATV_BLADERF_LOAD(get_board_name);
        SDR4ATV_BLADERF_LOAD(device_speed);
        SDR4ATV_BLADERF_LOAD(is_fpga_configured);
        SDR4ATV_BLADERF_LOAD(get_frequency_range);
        SDR4ATV_BLADERF_LOAD(set_frequency);
        SDR4ATV_BLADERF_LOAD(set_sample_rate);
        SDR4ATV_BLADERF_LOAD(set_bandwidth);
        SDR4ATV_BLADERF_LOAD(get_gain_range);
        SDR4ATV_BLADERF_LOAD(set_gain_mode);
        SDR4ATV_BLADERF_LOAD(set_gain);
        SDR4ATV_BLADERF_LOAD(set_bias_tee);
        SDR4ATV_BLADERF_LOAD(sync_config);
        SDR4ATV_BLADERF_LOAD(sync_rx);
        SDR4ATV_BLADERF_LOAD(sync_tx);
        SDR4ATV_BLADERF_LOAD(enable_module);
        SDR4ATV_BLADERF_LOAD(strerror);
#undef SDR4ATV_BLADERF_LOAD
        BladeRfVersion v{};
        if (usable)
            api.version(&v);
        usable = usable && v.major == 2 && v.minor >= 1;
        if (!usable)
            return;
        // 2.6.0 put a packed format before it
        api.formatMeta = v.minor >= 6 ? 2 : 1;
        api.log_set_verbosity(5); // critical errors only
    }
};

} // namespace

const BladeRfApi* BladeRfApi::get(std::string* error)
{
    static std::mutex mutex;
    static Library l;
    std::lock_guard<std::mutex> lk(mutex);
    // looked for again each time: it may have been installed since
    if (!l.handle)
        l.load();
    if (l.usable)
        return &l.api;
    if (error)
        *error = l.handle ? "SDR4ATV needs version 2 of the bladeRF library, 2.1 or later"
#if defined(_WIN32)
                          : "The bladeRF needs the software of Nuand, which is free to download: see nuand.com";
#else
                          : "The bladeRF needs its library: install it (Ubuntu, Debian: libbladerf2)";
#endif
    return nullptr;
}

} // namespace sdr4atv
