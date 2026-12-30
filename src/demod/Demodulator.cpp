// SPDX-License-Identifier: GPL-3.0-or-later
#include "Demodulator.h"

#include <cmath>

namespace sdr4atv {

std::unique_ptr<Demodulator> createSatDemodulator();
std::unique_ptr<Demodulator> createTerrestrialDemodulator();
std::unique_ptr<Demodulator> createAnalogueDemodulator();

double terrestrialRate(double widthHz)
{
    return std::fabs(widthHz - kT2Width) < 1e3 ? 131e6 / 71.0 : widthHz * 8.0 / 7.0;
}

double terrestrialOccupied(double widthHz)
{
    return terrestrialRate(widthHz) * 6817.0 / 8192.0;
}

double DemodConfig::occupiedHz() const
{
    if (mode == RxMode::Terrestrial)
        return widthHz > 0.0 ? terrestrialOccupied(widthHz) : 0.0;
    if (mode == RxMode::Analogue)
        return am ? kAmAtvHigh - kAmAtvLow : kFmAtvWidth;
    return symbolRate * (1.0 + (rollOff > 0.0 ? rollOff : 0.35));
}

std::unique_ptr<Demodulator> Demodulator::create(RxMode mode)
{
    return mode == RxMode::Terrestrial ? createTerrestrialDemodulator()
           : mode == RxMode::Analogue ? createAnalogueDemodulator()
                                      : createSatDemodulator();
}

} // namespace sdr4atv
