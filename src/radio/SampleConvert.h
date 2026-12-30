// SPDX-License-Identifier: GPL-3.0-or-later
//
// Integer samples of the radios to complex floats of about -1..1.
#pragma once

#include <complex>
#include <cstddef>
#include <cstdint>

namespace sdr4atv {

inline void convertS8(const int8_t* in, std::complex<float>* out, size_t n)
{
    float* o = reinterpret_cast<float*>(out);
    for (size_t i = 0; i < 2 * n; i++)
        o[i] = float(in[i]) * (1.0f / 128.0f);
}

inline void convertU8(const uint8_t* in, std::complex<float>* out, size_t n)
{
    float* o = reinterpret_cast<float*>(out);
    for (size_t i = 0; i < 2 * n; i++)
        o[i] = (float(in[i]) - 127.4f) * (1.0f / 128.0f);
}

inline void convertS16(const int16_t* in, std::complex<float>* out, size_t n, float fullScale)
{
    float* o = reinterpret_cast<float*>(out);
    const float k = 1.0f / fullScale;
    for (size_t i = 0; i < 2 * n; i++)
        o[i] = float(in[i]) * k;
}

} // namespace sdr4atv
