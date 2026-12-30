// SPDX-License-Identifier: GPL-3.0-or-later
#include "SettingsStore.h"
#include "AppPaths.h"

#include <QDir>
#include <QSettings>

namespace sdr4atv {

QVariantMap SettingsStore::defaults()
{
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    const QString camera = "/dev/video0";
#else
    const QString camera; // first camera found (DirectShow name / Android camera id)
#endif
    return {
        // interface
        { "language", "" },          // "" = as the system, "en", "fr"
        { "tab", 0 },                // 0 = receive, 1 = transmit, 2 = settings
        { "mobileTab", 0 },          // phone layout: last page of the transmitter
        { "expert", false },
        // ---- transmitter: source
        { "sourceType", 3 },
        { "videoDevice", camera },
        { "videoInputFormat", "" },
        { "captureSize", "1280x720" },
        { "captureFps", 30 },
        { "audioDevice", "default" },
        { "filePath", "" },
        { "loop", true },
        { "tsPath", "" },
        { "url", "udp://@:1234" },
        { "patternTitle", "" },      // empty = the callsign
        { "continuousTone", false },
        // encoding
        { "videoCodec", 2 },
        { "videoFormat", 0 },
        { "videoBitrateKbps", 0 },
        { "preset", "veryfast" },
        { "audioCodec", 1 },
        { "audioBitrateKbps", 32 },
        { "audioLanguage", "fra" },
        // service
        { "serviceName", "SDR4ATV" },  // the callsign
        { "providerName", "SDR4ATV" },
        { "networkName", "DATV" },
        { "eventName", "Amateur television" },
        { "serviceId", 1 },
        { "lcn", 1 },
        { "onid", 0x20FA },
        { "tsid", 1 },
        { "networkId", 0x20FA },
        // teletext (the pages themselves are in teletext.tti)
        { "dvbTeletext", false },    // in the transport stream; analogue: anaTeletext
        { "ttLabel", "" },           // start of the header row, empty = service name
        { "ttHidden", "" },          // automatic pages removed by the user
        // modulation
        { "standard", 3 },           // 0 = DVB-T, 1 = DVB-T2, 2 = DVB-S, 3 = DVB-S2, 4 = analogue
        { "dvbtFft", 0 },
        { "dvbtCons", 0 },
        { "dvbtRate", 0 },
        { "dvbtGuard", 0 },
        { "dvbtCellId", 0 },
        { "bandwidthMHz", 1.0 },     // DVB-T, DVB-T2
        { "t2Fft", 3 },
        { "t2Extended", false },
        { "t2Guard", 4 },
        { "t2Pilot", 1 },
        { "t2Cons", 0 },
        { "t2Rotation", true },
        { "t2Rate", 0 },
        { "t2Short", false },
        { "t2L1Mod", 0 },
        { "t2DataSymbols", 0 },
        { "t2FecBlocks", 0 },
        { "t2TiBlocks", 0 },
        { "t2Hem", false },
        { "t2Version", 0 },
        { "symbolRateKs", 333.0 },   // DVB-S / DVB-S2 symbol rate, kS/s
        { "dvbsRate", 0 },
        { "s2Cons", 0 },
        { "s2Rate", 5 },
        { "s2Short", false },
        { "s2Pilots", false },
        { "s2RollOff", 0 },
        { "s2Gold", 0 },
        { "anaSystem", 2 },          // 0 = AM (PAL B/G), 2 = FM-ATV
        { "anaColour", true },
        { "anaTeletext", false },
        { "anaWss", false },
        { "anaWide", false },        // 16:9 anamorphic picture
        { "anaBackoffDb", 0.0 },     // analogue: back-off from the peak level
        { "anaFmDeviationMHz", 8.0 }, // FM-ATV: MHz per volt at the pre-emphasis cross-over
        { "anaFmSubcarrierMHz", 6.5 }, // FM-ATV: sound subcarrier
        // frequency on the air, and local oscillator of a transverter (0 = none)
        { "txFreqMHz", 437.0 },
        { "txLoMHz", 0.0 },
        { "fineOffsetKHz", 0.0 },
        // radio of the transmitter
        { "outputMode", 0 },         // 0 = HackRF, 1 = IQ file, 2 = Pluto / Pluto+, 3 = LimeSDR, 4 = bladeRF
        { "hackrfSerial", "" },
        { "txGain", 0 },
        { "ampEnabled", false },
        { "backoffDb", 12.0 },
        { "plutoDevice", "" },              // "" = first on USB, "network", or a USB serial number
        { "plutoAddress", "192.168.2.1" },  // network name or address
        { "plutoGainDb", -50.0 },           // attenuation of the Pluto, -89.75..0 dB
        { "limeSerial", "" },
        { "limeGainDb", 0.0 },              // 0..73 dB
        { "bladerfSerial", "" },
        { "bladerfGainDb", 0.0 },           // 0..66 dB, 60 = about 0 dBm
        { "iqFilePath", QDir(AppPaths::recordingsDir()).filePath("sdr4atv.cs8") },
        // ---- receiver
        { "rxFreqMHz", 437.0 },      // on the air
        { "rxLoMHz", 0.0 },          // local oscillator of an LNB or a converter, 0 = none
        { "rxMode", 0 },             // 0 = DVB-S or S2, 1 = DVB-S, 2 = DVB-S2, 3 = DVB-T or T2, 4 = analogue
        { "rxAnaSystem", 2 },        // 0 = AM (PAL B/G), 2 = FM-ATV, as anaSystem
        { "rxAnaSoundMHz", 0.0 },    // sound carrier, 0 = found by itself
        { "rxSymbolRateKs", 0.0 },   // 0 = found by itself
        { "rxWidthMHz", 0.0 },       // DVB-T, 1.7 = DVB-T2, 0 = found by itself
        { "rxRollOff", 0.0 },        // 0 = automatic
        { "rxScrambling", -1 },      // DVB-S2 physical layer scrambling, -1 = automatic
        { "rxStreamId", -1 },        // DVB-S2 multistream, -1 = the first one
        { "rxSpanMHz", 0.0 },        // sample rate, 0 = automatic
        { "rxVolume", 0.8 },
        { "rxMuted", false },
        { "rxAudioDevice", "" },
        { "rxUdp", false },
        { "rxUdpAddress", "127.0.0.1:1234" },
        { "rxDirectory", AppPaths::recordingsDir() },
        // radio of the receiver
        // 0 = HackRF, 1 = Pluto, 2 = LimeSDR, 3 = RTL-SDR, 4 = IQ recording, 5 = Airspy,
        // 6 = HydraSDR, 7 = SDRplay, 8 = Fobos, 9 = bladeRF
        { "rxRadio", 3 },
        { "rxPpm", 0.0 },
        { "rxBiasTee", false },
        { "rxHackrfSerial", "" },
        { "rxHackrfLna", 24.0 },
        { "rxHackrfVga", 20.0 },
        { "rxHackrfAmp", false },
        { "rxRtlSerial", "" },
        { "rxRtlGain", 30.0 },
        { "rxRtlAgc", false },
        { "rxAirspySerial", "" },
        { "rxAirspyGain", 12 },          // step 0..21
        { "rxAirspySensitive", false },  // gain table: linearity or sensitivity
        { "rxHydraSerial", "" },
        { "rxHydraGain", 12 },
        { "rxHydraSensitive", false },
        { "rxHydraInput", 0 },           // 0 = ANT, 1 = CABLE1, 2 = CABLE2
        { "rxSdrplaySerial", "" },
        { "rxSdrplayGain", 20.0 },       // of the intermediate frequency, 0..39 dB
        { "rxSdrplayLna", 6 },           // step 0..9
        { "rxSdrplayAgc", true },
        { "rxSdrplayInput", 0 },         // 0 = A or tuner 1, 1 = B or tuner 2, 2 = C
        { "rxSdrplayFilters", true },    // against FM and DAB broadcasters
        { "rxFobosSerial", "" },
        { "rxFobosGain", 16 },           // step 0..31
        { "rxFobosLna", 2 },             // step 0..3
        { "rxBladerfSerial", "" },
        { "rxBladerfGain", 30.0 },       // 0..60 dB
        { "rxBladerfAgc", true },
        { "rxPlutoDevice", "" },
        { "rxPlutoAddress", "192.168.2.1" },
        { "rxPlutoGain", 40.0 },
        { "rxPlutoAgc", true },
        { "rxLimeSerial", "" },
        { "rxLimeGain", 40.0 },
        { "rxLimeAntenna", 255 },    // 255 = automatic, 1 = LNAH, 2 = LNAL, 3 = LNAW
        { "rxIqPath", "" },
        { "rxIqRateMHz", 2.4 },      // files without a header
        { "rxIqLoop", true },
    };
}

SettingsStore::SettingsStore(QObject* parent) : QQmlPropertyMap(this, parent)
{
    const auto st = AppPaths::settings();
    const QVariantMap def = defaults();
    for (auto it = def.constBegin(); it != def.constEnd(); ++it) {
        QVariant v = st->value(it.key(), it.value());
        // keep the type of the default (QSettings returns strings for ini files)
        if (v.metaType() != it.value().metaType() && v.canConvert(it.value().metaType()))
            v.convert(it.value().metaType());
        insert(it.key(), v);
    }
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(500);
    connect(&m_saveTimer, &QTimer::timeout, this, &SettingsStore::save);
    connect(this, &QQmlPropertyMap::valueChanged, this, [this](const QString& key, const QVariant&) {
        scheduleSave();
        emit changed(key);
    });
}

void SettingsStore::set(const QString& k, const QVariant& v)
{
    if (value(k) == v)
        return;
    insert(k, v);
    scheduleSave();
    emit changed(k);
}

void SettingsStore::resetToDefaults()
{
    const QVariantMap def = defaults();
    for (auto it = def.constBegin(); it != def.constEnd(); ++it)
        set(it.key(), it.value());
}

QVariant SettingsStore::updateValue(const QString& key, const QVariant& input)
{
    const QVariant cur = value(key);
    QVariant v = input;
    if (cur.isValid() && v.metaType() != cur.metaType() && v.canConvert(cur.metaType()))
        v.convert(cur.metaType());
    return v;
}

void SettingsStore::scheduleSave() { m_saveTimer.start(); }

void SettingsStore::save()
{
    const auto st = AppPaths::settings();
    for (const QString& k : keys())
        st->setValue(k, value(k));
}

} // namespace sdr4atv
