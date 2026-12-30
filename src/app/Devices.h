// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>
#include <QVariantList>

namespace sdr4atv {

struct Devices {
    // [{ path, name }] cameras: V4L2 nodes (Linux), DirectShow names
    // (Windows), Qt Multimedia ids (Android)
    static QVariantList cameras();
    // [{ id, name }] microphones: PulseAudio sources (Linux), DirectShow
    // (Windows), Qt Multimedia (Android), plus "none" and "default"
    static QVariantList audioInputs();
    // [{ serial, name }]
    static QVariantList hackrfs(QString* error = nullptr);
    // [{ serial, name }] Pluto and Pluto+ on USB
    static QVariantList plutos();
    // [{ serial, name }] error: the LimeSuite library is missing
    static QVariantList limes(QString* error = nullptr);
    // [{ serial, name }] receivers
    static QVariantList rtlsdrs();
    static QVariantList airspys(); // R2 and Mini
    static QVariantList hydras();  // HydraSDR RFOne
    // SDRplay RSP. error: the SDRplay API is missing, or does not run
    static QVariantList sdrplays(QString* error = nullptr);
    static QVariantList fobos(); // RigExpert Fobos SDR
    // Nuand bladeRF. error: its library is missing
    static QVariantList bladerfs(QString* error = nullptr);
    // [{ id, name }] sound outputs, the default one first
    static QVariantList audioOutputs();
};

} // namespace sdr4atv
