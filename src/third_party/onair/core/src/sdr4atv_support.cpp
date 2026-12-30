// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Kristijonas Adomaitis and OnAir contributors
//
// Added for SDR4ATV (2026). The satellite receiver of OnAir links to a few
// functions of parts that SDR4ATV leaves out:
//  - rrcAt() comes from its test signal generator (dvbs_gen.cpp), copied here;
//  - TsDemux lists the programmes of multicast streams found in IP traffic.
//    SDR4ATV analyses the transport stream itself (src/rx/TsInspector), so these
//    do nothing;
//  - diag: the debug log of OnAir, off;
//  - GpuLdpc::dedicatedMemoryMb(), which the Windows code asks for and the
//    backend without a GPU (gpu_ldpc_stub.cpp) does not have.
#include "dect2/common/diag.h"
#include "dect2/common/mathconst.h"
#include "dect2/dsp/gpu_ldpc.h"
#include "dect2/tv/ts.h"

#include <cmath>

namespace dect2 {

namespace dvbs {
using math::kPi;

double rrcAt(double t, double a)
{
    const double eps = 1e-9;
    if (std::fabs(t) < eps)
        return 1 - a + 4 * a / kPi;
    if (a > 0 && std::fabs(std::fabs(4 * a * t) - 1) < 1e-7)
        return a / std::sqrt(2.0) *
               ((1 + 2 / kPi) * std::sin(kPi / (4 * a)) + (1 - 2 / kPi) * std::cos(kPi / (4 * a)));
    const double num = std::sin(kPi * t * (1 - a)) + 4 * a * t * std::cos(kPi * t * (1 + a));
    const double den = kPi * t * (1 - (4 * a * t) * (4 * a * t));
    return num / den;
}
} // namespace dvbs

#if defined(_WIN32)
size_t GpuLdpc::dedicatedMemoryMb() const { return 0; }
#endif

void TsDemux::feed(const uint8_t*) {}
TsSnapshot TsDemux::snapshot() const { return {}; }
const char* TsService::typeName() const { return ""; }

} // namespace dect2

namespace dect2::diag {
std::atomic<bool>& debugFlag()
{
    static std::atomic<bool> off{ false };
    return off;
}
void emit(Level, int, const char*, ...) {}
bool due(std::atomic<int64_t>&, double) { return false; }
} // namespace dect2::diag
