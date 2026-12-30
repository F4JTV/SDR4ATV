// SPDX-License-Identifier: GPL-3.0-or-later
//
// Windows, Visual Studio: the receivers of OnAir are written for GCC and Clang.
// They are compiled by clang-cl, the Clang of Visual Studio, whose objects link
// with those of cl.exe. This header is read before each file and fills the
// differences between clang-cl and Clang elsewhere.
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <complex>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

// before __GNUC__ is defined below: this header must not take Clang for MinGW
#if defined(_WIN32)
#include <windows.h>
#endif

#include <immintrin.h>
#if defined(_MSC_VER)
#include <intrin.h>
#else
#include <cpuid.h>
#endif

// <immintrin.h> leaves out the instruction sets that the whole file is not
// compiled for; the functions that use them are marked with target("avx2")
#include <avxintrin.h>
#include <avx2intrin.h>
#include <fmaintrin.h>
#include <avx512fintrin.h>
#include <avx512vlintrin.h>
#include <avx512bwintrin.h>
#include <avx512dqintrin.h>
#include <avx512vlbwintrin.h>
#include <avx512vldqintrin.h>

// The Clang library that holds these two is not linked by link.exe
inline bool sdr4atvCpuSupports(const char* what)
{
    static const auto found = [] {
        struct {
            bool avx2 = false, fma = false, avx512f = false, avx512vl = false;
        } f;
        const auto cpuid = [](unsigned leaf, unsigned* r) {
#if defined(_MSC_VER)
            int v[4];
            __cpuidex(v, int(leaf), 0);
            for (int i = 0; i < 4; i++)
                r[i] = unsigned(v[i]);
#else
            __cpuid_count(leaf, 0, r[0], r[1], r[2], r[3]);
#endif
        };
        unsigned r[4] = {};
        cpuid(0, r);
        const unsigned last = r[0];
        cpuid(1, r);
        if (last < 7 || !(r[2] & (1u << 27))) // OSXSAVE
            return f;
        unsigned low = 0, high = 0;
        __asm__ volatile("xgetbv" : "=a"(low), "=d"(high) : "c"(0));
        const bool ymm = (low & 0x06) == 0x06, zmm = (low & 0xE6) == 0xE6; // kept by the system
        const bool fma = r[2] & (1u << 12);
        cpuid(7, r);
        f.fma = ymm && fma;
        f.avx2 = ymm && (r[1] & (1u << 5));
        f.avx512f = zmm && (r[1] & (1u << 16));
        f.avx512vl = zmm && (r[1] & (1u << 31));
        return f;
    }();
    return !std::strcmp(what, "avx2")      ? found.avx2
           : !std::strcmp(what, "fma")     ? found.fma
           : !std::strcmp(what, "avx512f") ? found.avx512f
                                           : !std::strcmp(what, "avx512vl") && found.avx512vl;
}
#define __builtin_cpu_init() ((void)0)
#define __builtin_cpu_supports(what) sdr4atvCpuSupports(what)

// What the sources look at to recognise a GCC-like compiler
#if !defined(__GNUC__)
#define __GNUC__ 4
#endif
