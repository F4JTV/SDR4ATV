// SPDX-License-Identifier: GPL-3.0-or-later
//
// Amateur bands and their television segments, to warn before transmitting.
// Bands: allocations of Region 1 as used in France. Segments: band plan of IARU
// Region 1 (VHF Handbook 10.03, 2026); wideband transponder of QO-100 (BATC /
// AMSAT-DL). National rules may differ: this only informs.
#pragma once

#include <QCoreApplication>
#include <QString>

namespace sdr4atv {

class BandPlan
{
    Q_DECLARE_TR_FUNCTIONS(BandPlan)
public:
    struct Verdict {
        int level = 0; // 0 = television segment, 1 = remark, 2 = outside the amateur bands
        QString text;
    };

    // lowMHz..highMHz: what the signal occupies on the air
    static Verdict check(double lowMHz, double highMHz, bool analog)
    {
        struct Range {
            double low, high;
        };
        static const Range bands[] = { { 50, 52 },     { 144, 146 },     { 430, 440 },     { 1240, 1300 }, { 2300, 2450 },
                                       { 5650, 5850 }, { 10000, 10500 }, { 24000, 24250 }, { 47000, 47200 } };
        static const Range segments[] = { { 436, 438 },   { 1243.25, 1260 }, { 1272, 1290.994 }, { 2322, 2355 },
                                          { 2370, 2392 }, { 2401.5, 2410 },  { 2427, 2443 } };
        const auto inside = [&](const Range& r) { return lowMHz >= r.low - 1e-6 && highMHz <= r.high + 1e-6; };
        const QString span = tr("%1 to %2 MHz").arg(lowMHz, 0, 'f', 3).arg(highMHz, 0, 'f', 3);
        const Range* band = nullptr;
        for (const Range& r : bands)
            if (inside(r))
                band = &r;
        Verdict v;
        if (!band) {
            v.level = 2;
            v.text = tr("Outside the amateur bands: this signal occupies %1. Only on a cable, with attenuators.").arg(span);
            return v;
        }
        if (band->low == 430 && analog) {
            v.level = 1;
            v.text = tr("The IARU Region 1 band plan has not allowed analogue television on 70 cm since 2021. Use DATV around 437 MHz, or another band.");
            return v;
        }
        for (const Range& r : segments)
            if (inside(r)) {
                if (r.low == 2401.5)
                    v.text = tr("Uplink of the QO-100 wideband transponder: keep your signal at least 1 dB below the beacon.");
                else if (lowMHz >= 1258 || (r.low == 1243.25 && highMHz > 1258))
                    v.text = tr("Television segment. From 1258 to 1300 MHz, power limits that protect Galileo are being introduced country by country: check the rules in force.");
                else
                    v.text = tr("Television segment of the band.");
                return v;
            }
        v.level = 1;
        v.text = tr("In an amateur band, but outside the television segments of the IARU Region 1 band plan (%1).").arg(span);
        return v;
    }
};

} // namespace sdr4atv
