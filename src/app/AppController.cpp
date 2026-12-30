// SPDX-License-Identifier: GPL-3.0-or-later
#include "AppController.h"
#include "../core/FileIo.h"
#include "../media/DvbTeletext.h"
#include "../media/MediaPipeline.h"
#include "../modulator/TeletextPages.h"
#include "../bladerf/BladeRfApi.h"
#include "../bladerf/BladeRfSink.h"
#include "../lime/LimeApi.h"
#include "../pluto/PlutoDevice.h"
#include "../pluto/PlutoSink.h"
#include "BandPlan.h"
#include "Devices.h"
#include "../media/QtCapture.h"
#if defined(Q_OS_ANDROID)
#include "../platform/AndroidPlatform.h"
#endif
#include "EngineText.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFileInfo>
#if !defined(Q_OS_ANDROID)
#include <QProcess>
#endif
#include <QTimeZone>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>
#include <vector>

namespace sdr4atv {

namespace {

struct VideoFormat {
    int w, h, fps;
    bool wide;
};
const VideoFormat kFormats[] = {
    { 720, 576, 25, true },   { 720, 576, 25, false },  { 1280, 720, 25, true },
    { 1280, 720, 50, true },  { 1920, 1080, 25, true }, { 1920, 1080, 50, true },
    { 640, 360, 25, true },   { 480, 270, 25, true },   { 480, 270, 12, true }, // very narrow channels
};

// Transmit presets: each one sets everything (standard and parameters,
// frequency, picture and sound encoding), in this order (settings that others
// are checked against first). Frequencies: IARU Region 1 band plan: 70 cm DATV
// centred on 437 MHz, 23 cm 1243.25-1260 and 1272-1291 MHz, 13 cm 2322-2355 and
// 2370-2392 MHz; QO-100 wideband transponder (BATC / AMSAT-DL band plan):
// uplink = downlink - 8089.5 MHz.
struct AmateurPreset {
    const char* name;
    std::vector<std::pair<const char*, QVariant>> settings;
};

// Teletext is not part of a preset: it stays as the user left it, and is not
// sent where it does not fit
const std::vector<AmateurPreset>& amateurPresetList()
{
    using V = std::vector<std::pair<const char*, QVariant>>;
    // videoFormat: 0 = 720x576 16:9, 6 = 640x360, 7 = 480x270
    // DVB-S2, normal frames without pilots (what Portsdown/Ryde use), roll-off 0.35
    auto s2 = [](double srKs, int cons, int rate, double freqMHz, int vcodec, int abitrate, int format = 0) {
        return V{ { "standard", 3 },         { "symbolRateKs", srKs },   { "s2Cons", cons },
                  { "s2Short", false },      { "s2Rate", rate },         { "s2Pilots", false },
                  { "s2RollOff", 0 },        { "s2Gold", 0 },            { "txFreqMHz", freqMHz },
                  { "txLoMHz", 0.0 },        { "videoCodec", vcodec },   { "videoFormat", format },
                  { "videoBitrateKbps", 0 }, { "audioCodec", 1 },        { "audioBitrateKbps", abitrate } };
    };
    auto dvbs = [](double srKs, int rate, double freqMHz, int vcodec, int abitrate) {
        return V{ { "standard", 2 },        { "symbolRateKs", srKs },  { "dvbsRate", rate },
                  { "txFreqMHz", freqMHz }, { "txLoMHz", 0.0 },        { "videoCodec", vcodec },
                  { "videoFormat", 0 },     { "videoBitrateKbps", 0 }, { "audioCodec", 1 },
                  { "audioBitrateKbps", abitrate } };
    };
    auto dvbt = [](double bwMHz, int cons, int rate, double freqMHz, int vcodec, int abitrate, int format = 0) {
        return V{ { "standard", 0 },         { "dvbtFft", 0 },          { "dvbtCons", cons },
                  { "dvbtRate", rate },      { "dvbtGuard", 0 },        { "bandwidthMHz", bwMHz },
                  { "txFreqMHz", freqMHz },  { "txLoMHz", 0.0 },        { "videoCodec", vcodec },
                  { "videoFormat", format }, { "videoBitrateKbps", 0 }, { "audioCodec", 1 },
                  { "audioBitrateKbps", abitrate } };
    };
    auto atv = [](int system, double freqMHz) {
        return V{ { "standard", 4 },        { "anaSystem", system },    { "txFreqMHz", freqMHz },
                  { "txLoMHz", 0.0 },       { "anaColour", true },      { "anaWss", false },
                  { "anaWide", false },     { "anaFmDeviationMHz", 8.0 }, { "anaFmSubcarrierMHz", 6.5 } };
    };
    static const std::vector<AmateurPreset> list = {
        { QT_TRANSLATE_NOOP("Presets", "QO-100 uplink 2409.75 MHz: DVB-S2 QPSK 2/3, 333 kS/s"),
          s2(333, 0, 5, 2409.75, 2, 32) },
        { QT_TRANSLATE_NOOP("Presets", "QO-100 uplink 2409.75 MHz: DVB-S2 QPSK 3/4, 250 kS/s"),
          s2(250, 0, 6, 2409.75, 2, 32) },
        // 3/4 rather than 2/3: at 125 kS/s, 2/3 leaves less than 64 kbit/s for the video
        { QT_TRANSLATE_NOOP("Presets", "QO-100 uplink 2407.50 MHz: DVB-S2 QPSK 3/4, 125 kS/s"),
          s2(125, 0, 6, 2407.5, 2, 32, 6) },
        { QT_TRANSLATE_NOOP("Presets", "QO-100 uplink 2405.25 MHz: DVB-S2 QPSK 2/3, 1 MS/s"),
          s2(1000, 0, 5, 2405.25, 1, 64) },
        { QT_TRANSLATE_NOOP("Presets", "70 cm DATV 437 MHz: DVB-S2 QPSK 2/3, 333 kS/s"),
          s2(333, 0, 5, 437.0, 2, 32) },
        { QT_TRANSLATE_NOOP("Presets", "70 cm DATV 437 MHz: DVB-S2 QPSK 3/4, 1 MS/s"),
          s2(1000, 0, 6, 437.0, 1, 64) },
        { QT_TRANSLATE_NOOP("Presets", "70 cm DATV 437 MHz: DVB-S QPSK 1/2, 1 MS/s"),
          dvbs(1000, 0, 437.0, 1, 64) },
        { QT_TRANSLATE_NOOP("Presets", "70 cm DATV 437 MHz: DVB-T 1 MHz QPSK 1/2"),
          dvbt(1.0, 0, 0, 437.0, 2, 32) },
        { QT_TRANSLATE_NOOP("Presets", "70 cm DATV 437 MHz: DVB-T 500 kHz QPSK 1/2"),
          dvbt(0.5, 0, 0, 437.0, 2, 32) },
        { QT_TRANSLATE_NOOP("Presets", "70 cm DATV 437 MHz: DVB-T 333 kHz QPSK 2/3"),
          dvbt(0.333, 0, 1, 437.0, 2, 32) },
        { QT_TRANSLATE_NOOP("Presets", "70 cm DATV 437 MHz: DVB-T 150 kHz 16-QAM 1/2"),
          dvbt(0.15, 1, 0, 437.0, 2, 32, 6) },
        { QT_TRANSLATE_NOOP("Presets", "70 cm DATV 437 MHz: DVB-T2 1.7 MHz QPSK 1/2"),
          V{ { "standard", 1 },       { "t2Fft", 3 },           { "t2Extended", false },
             { "t2Guard", 4 },        { "t2Pilot", 1 },         { "t2Cons", 0 },
             { "t2Rate", 0 },         { "t2L1Mod", 0 },         { "t2Rotation", true },
             { "t2Short", false },    { "t2DataSymbols", 0 },   { "t2FecBlocks", 0 },
             { "t2TiBlocks", 0 },     { "txFreqMHz", 437.0 },   { "txLoMHz", 0.0 },
             { "videoCodec", 1 },     { "videoFormat", 0 },     { "videoBitrateKbps", 0 },
             { "audioCodec", 1 },     { "audioBitrateKbps", 64 } } },
        { QT_TRANSLATE_NOOP("Presets", "23 cm DATV 1255 MHz: DVB-S2 QPSK 2/3, 1 MS/s"),
          s2(1000, 0, 5, 1255.0, 1, 64) },
        { QT_TRANSLATE_NOOP("Presets", "23 cm DATV 1255 MHz: DVB-S QPSK 3/4, 2 MS/s"),
          dvbs(2000, 2, 1255.0, 1, 64) },
        { QT_TRANSLATE_NOOP("Presets", "23 cm DATV 1280 MHz: DVB-S QPSK 3/4, 2 MS/s"),
          dvbs(2000, 2, 1280.0, 1, 64) },
        { QT_TRANSLATE_NOOP("Presets", "23 cm DATV 1255 MHz: DVB-T 2 MHz QPSK 2/3"),
          dvbt(2.0, 0, 1, 1255.0, 1, 64) },
        { QT_TRANSLATE_NOOP("Presets", "13 cm DATV 2380 MHz: DVB-S2 QPSK 3/4, 2 MS/s"),
          s2(2000, 0, 6, 2380.0, 1, 64) },
        { QT_TRANSLATE_NOOP("Presets", "23 cm FM-ATV 1280 MHz: PAL, sound subcarrier 6.5 MHz"), atv(2, 1280.0) },
        { QT_TRANSLATE_NOOP("Presets", "13 cm FM-ATV 2380 MHz: PAL, sound subcarrier 6.5 MHz"), atv(2, 2380.0) },
        { QT_TRANSLATE_NOOP("Presets", "70 cm AM-ATV 434.25 MHz: PAL, FM sound 5.5 MHz (cable)"), atv(0, 434.25) },
        // to test receivers on a cable: the band that comes out of a QO-100 LNB
        // with a 9750 MHz local oscillator
        { QT_TRANSLATE_NOOP("Presets", "Cable, QO-100 beacon at 741.50 MHz: DVB-S2 QPSK 4/5, 1.5 MS/s"),
          s2(1500, 0, 7, 741.5, 1, 64) },
        { QT_TRANSLATE_NOOP("Presets", "Cable, QO-100 wide at 744.75 MHz: DVB-S2 QPSK 2/3, 1 MS/s"),
          s2(1000, 0, 5, 744.75, 1, 64) },
        { QT_TRANSLATE_NOOP("Presets", "Cable, QO-100 narrow at 749.25 MHz: DVB-S2 QPSK 2/3, 333 kS/s"),
          s2(333, 0, 5, 749.25, 2, 32) },
        { QT_TRANSLATE_NOOP("Presets", "Cable, QO-100 very narrow at 747.00 MHz: DVB-S2 QPSK 3/4, 125 kS/s"),
          s2(125, 0, 6, 747.0, 2, 32, 6) },
    };
    return list;
}

const QStringList kLiveKeys = { "txGain", "plutoGainDb", "limeGainDb", "bladerfGainDb", "ampEnabled", "backoffDb", "anaBackoffDb" };

} // namespace

AppController::AppController(QObject* parent) : QObject(parent)
{
    connect(&m_settings, &SettingsStore::changed, this, &AppController::onSettingChanged);
    m_recompute.setSingleShot(true);
    m_recompute.setInterval(0);
    connect(&m_recompute, &QTimer::timeout, this, &AppController::recompute);
    m_poll.setInterval(200);
    connect(&m_poll, &QTimer::timeout, this, &AppController::poll);
    m_poll.start();
    recompute();
    refreshDevices();
}

AppController::~AppController()
{
    endPlutoCheck();
    m_engine.stop();
}

void AppController::onSettingChanged(const QString& key)
{
    if (m_cameraPreviewOn && (key == "sourceType" || key == "videoDevice" || key == "captureSize" || key == "captureFps"))
        QTimer::singleShot(0, this, &AppController::updateCameraPreview);
    // Keep the DVB-T2 guard interval and pilot pattern on valid combinations.
    if (key == "t2Fft" || key == "t2Guard") {
        const int fft = m_settings.i("t2Fft");
        if (!t2GuardAllowed(fft, m_settings.i("t2Guard"))) {
            for (int g : { 1, 2, 4, 0, 3, 5, 6 })
                if (t2GuardAllowed(fft, g)) {
                    m_settings.set("t2Guard", g);
                    break;
                }
        }
        const auto pps = validT2PilotPatterns(fft, m_settings.i("t2Guard"));
        const int cur = m_settings.i("t2Pilot");
        if (!pps.empty() && std::find(pps.begin(), pps.end(), cur) == pps.end())
            m_settings.set("t2Pilot", pps.front());
        if (fft < 3 && m_settings.b("t2Extended"))
            m_settings.set("t2Extended", false);
    }
    // Keep the DVB-S2 code rate on a MODCOD that exists for the constellation
    if (key == "s2Cons" || key == "s2Short" || key == "s2Rate") {
        const int c = m_settings.i("s2Cons");
        const bool sh = m_settings.b("s2Short");
        if (!s2ModcodAllowed(c, m_settings.i("s2Rate"), sh)) {
            int best = -1;
            for (int r = 0; r < 11; r++)
                if (s2ModcodAllowed(c, r, sh) &&
                    (best < 0 || std::abs(r - m_settings.i("s2Rate")) <
                                     std::abs(best - m_settings.i("s2Rate"))))
                    best = r;
            if (best >= 0)
                m_settings.set("s2Rate", best);
        }
    }
    // The only DVB-T2 channel for amateurs, and a width that DVB-T has
    if (key == "standard") {
        if (m_settings.i("standard") == 1)
            m_settings.set("bandwidthMHz", 1.7);
        else if (m_settings.i("standard") == 0 && m_settings.d("bandwidthMHz") == 1.7)
            m_settings.set("bandwidthMHz", 2.0);
    }
    if (key == "audioCodec") {
        static const int def[] = { 128, 64, 192, 96 };
        m_settings.set("audioBitrateKbps", def[std::clamp(m_settings.i("audioCodec"), 0, 3)]);
    }
    if (kLiveKeys.contains(key) && m_running) {
        if (key == "txGain" && radio() == OutputMode::HackRf)
            m_engine.setTxGain(m_settings.i("txGain"));
        else if (key == "limeGainDb" && radio() == OutputMode::Lime)
            m_engine.setTxGain(m_settings.d("limeGainDb"));
        else if (key == "bladerfGainDb" && radio() == OutputMode::BladeRf)
            m_engine.setTxGain(m_settings.d("bladerfGainDb"));
        else if (key == "plutoGainDb" && pluto())
            m_engine.setTxGain(m_settings.d("plutoGainDb"));
        else if (key == "ampEnabled")
            m_engine.setAmp(m_settings.b("ampEnabled"));
        else if (key == "backoffDb" && !analog())
            m_engine.setBackoff(m_settings.d("backoffDb"));
        else if (key == "anaBackoffDb" && analog())
            m_engine.setBackoff(m_settings.d("anaBackoffDb"));
    }
    if ((key.contains("lutoDevice") || key.contains("lutoAddress") || key == "outputMode" || key == "rxRadio") && !m_plutoInfo.isEmpty()) {
        endPlutoCheck();
        m_plutoInfo.clear();
        emit plutoInfoChanged();
    }
    m_recompute.start();
}

double AppController::bandwidthHz() const
{
    if (analog() && m_settings.i("anaSystem") != 2)
        return 8e6; // PAL B/G channel
    if (analog() || satellite()) { // the signal itself
        const ModulatorInfo info = computeModulatorInfo(buildModConfig());
        return info.valid ? info.occupiedBandwidth : 0.0;
    }
    return m_settings.d("bandwidthMHz") * 1e6;
}

QVariantMap AppController::analogCarriers() const
{
    const bool fm = m_settings.i("anaSystem") == 2;
    const double vision = frequencyHz();
    return { { "fm", fm },
             { "vision", vision },
             { "sound", vision + analogSoundCarrier(AnalogSystem::PalBG) },
             { "subcarrier", m_settings.d("anaFmSubcarrierMHz") * 1e6 } };
}

// What the signal occupies on the air, and what the band plan says of it
QVariantMap AppController::bandCheck() const
{
    const double f = frequencyHz() / 1e6;
    const ModulatorInfo info = computeModulatorInfo(buildModConfig());
    double low = 0.0, high = 0.0;
    if (analog() && m_settings.i("anaSystem") != 2) {
        low = -1.25;
        high = 5.6;
    } else {
        high = info.valid ? info.occupiedBandwidth / 2e6 : 0.0;
        low = -high;
    }
    const auto v = BandPlan::check(f + low, f + high, analog());
    return { { "level", v.level }, { "text", v.text } };
}

QStringList AppController::amateurPresets() const
{
    QStringList l;
    for (const auto& p : amateurPresetList())
        l << QCoreApplication::translate("Presets", p.name);
    return l;
}

void AppController::applyAmateurPreset(int index)
{
    const auto& list = amateurPresetList();
    if (index < 0 || index >= int(list.size()))
        return;
    for (const auto& kv : list[size_t(index)].settings)
        m_settings.set(QString::fromLatin1(kv.first), kv.second);
}

double AppController::frequencyHz() const
{
    return m_settings.d("txFreqMHz") * 1e6 + m_settings.d("fineOffsetKHz") * 1e3;
}

double AppController::radioFrequencyHz() const { return frequencyHz() - m_settings.d("txLoMHz") * 1e6; }

ModulatorConfig AppController::buildModConfig() const
{
    ModulatorConfig c;
    c.standard = Standard(std::clamp(m_settings.i("standard"), 0, 4));
    if (isAnalog(c.standard)) {
        AnalogConfig& a = c.analog;
        const bool fm = m_settings.i("anaSystem") == 2;
        a.system = fm ? AnalogSystem::PalFm : AnalogSystem::PalBG;
        a.fmDeviationHz = m_settings.d("anaFmDeviationMHz") * 1e6;
        a.fmSubcarrierHz = m_settings.d("anaFmSubcarrierMHz") * 1e6;
        a.colour = m_settings.b("anaColour");
        a.nicam = false;
        a.teletext = m_settings.b("anaTeletext");
        a.teletextFeed = m_teletext.feed();
        a.wss = m_settings.b("anaWss");
        a.widescreen = m_settings.b("anaWide");
        a.serviceName = m_settings.s("serviceName").toStdString();
        a.channelName = "ATV";
        a.visionFrequencyHz = frequencyHz();
        c.bandwidthHz = fm ? 0.0 : 8e6; // FM-ATV: from the deviation (computeModulatorInfo)
    } else if (!isSatellite(c.standard)) {
        c.bandwidthHz = m_settings.d("bandwidthMHz") * 1e6;
    }
    const double sr = m_settings.d("symbolRateKs") * 1e3;
    c.dvbs.symbolRate = sr;
    c.dvbs.codeRate = m_settings.i("dvbsRate");
    c.dvbs2.symbolRate = sr;
    c.dvbs2.constellation = m_settings.i("s2Cons");
    c.dvbs2.codeRate = m_settings.i("s2Rate");
    c.dvbs2.shortFrames = m_settings.b("s2Short");
    c.dvbs2.pilots = m_settings.b("s2Pilots");
    c.dvbs2.rollOff = m_settings.i("s2RollOff");
    c.dvbs2.goldCode = m_settings.i("s2Gold");
    c.oversampling = 0; // automatic
    c.radio = radio() == OutputMode::Pluto     ? kPlutoLimits
              : radio() == OutputMode::Lime    ? kLimeLimits
              : radio() == OutputMode::BladeRf ? kBladeRfLimits
                                               : kHackRfLimits;
    // The receiver of the same radio runs at the rate of the transmitter: enough
    // for the signal that it listens to
    const bool usb3 = radio() == OutputMode::Lime || radio() == OutputMode::BladeRf;
    c.radio.minRate = std::clamp(m_minimumRate, c.radio.minRate, usb3 ? 12e6 : 6e6);
    c.dvbt.fft = m_settings.i("dvbtFft");
    c.dvbt.constellation = m_settings.i("dvbtCons");
    c.dvbt.codeRate = m_settings.i("dvbtRate");
    c.dvbt.guard = m_settings.i("dvbtGuard");
    c.dvbt.cellId = m_settings.i("dvbtCellId");
    c.dvbt.includeCellId = c.dvbt.cellId != 0;
    c.dvbt2.fft = m_settings.i("t2Fft");
    c.dvbt2.extended = m_settings.b("t2Extended") && c.dvbt2.fft >= 3;
    c.dvbt2.guard = m_settings.i("t2Guard");
    c.dvbt2.pilot = m_settings.i("t2Pilot");
    c.dvbt2.constellation = m_settings.i("t2Cons");
    c.dvbt2.rotation = m_settings.b("t2Rotation");
    c.dvbt2.codeRate = m_settings.i("t2Rate");
    c.dvbt2.shortFrames = m_settings.b("t2Short");
    c.dvbt2.l1Mod = m_settings.i("t2L1Mod");
    c.dvbt2.dataSymbols = m_settings.i("t2DataSymbols");
    c.dvbt2.fecBlocks = m_settings.i("t2FecBlocks");
    c.dvbt2.tiBlocks = m_settings.i("t2TiBlocks");
    c.dvbt2.highEfficiency = m_settings.b("t2Hem");
    c.dvbt2.version = m_settings.i("t2Version");
    return c;
}

TxConfig AppController::buildTxConfig() const
{
    TxConfig t;
    t.mod = buildModConfig();
    MediaConfig& m = t.media;
    m.source = SourceType(m_settings.i("sourceType"));
    m.videoDevice = m_settings.s("videoDevice").toStdString();
    m.videoInputFormat = m_settings.s("videoInputFormat").toStdString();
    const QStringList cs = m_settings.s("captureSize").split('x');
    if (cs.size() == 2) {
        m.captureWidth = cs[0].toInt();
        m.captureHeight = cs[1].toInt();
    }
    m.captureFps = m_settings.i("captureFps");
    m.audioDevice = m_settings.s("audioDevice").toStdString();
    m.filePath = m_settings.s("filePath").toStdString();
    m.loop = m_settings.b("loop");
    m.tsPath = m_settings.s("tsPath").toStdString();
    m.url = m_settings.s("url").toStdString();
    const QString title = m_settings.s("patternTitle").trimmed();
    m.patternTitle = (title.isEmpty() ? m_settings.s("serviceName") : title).toStdString();
    m.continuousTone = m_settings.b("continuousTone");
    m.videoCodec = VideoCodec(m_settings.i("videoCodec"));
    const int vf = std::clamp(m_settings.i("videoFormat"), 0, int(std::size(kFormats)) - 1);
    m.width = kFormats[vf].w;
    m.height = kFormats[vf].h;
    m.fpsNum = kFormats[vf].fps;
    m.fpsDen = 1;
    m.sdWide = kFormats[vf].wide;
    m.videoBitrate = m_settings.i("videoBitrateKbps") * 1000;
    m.preset = m_settings.s("preset").toStdString();
    m.audioCodec = AudioCodec(m_settings.i("audioCodec"));
    m.audioBitrate = m_settings.i("audioBitrateKbps") * 1000;
    m.audioLanguage = m_settings.s("audioLanguage").toStdString();
    m.muxrate = m_tsBitrate;
    if (!isAnalog(t.mod.standard) && digitalTeletext())
        m.teletext = m_teletext.feed();

    ServiceInfo& si = m.service;
    si.serviceName = m_settings.s("serviceName").toStdString();
    si.providerName = m_settings.s("providerName").toStdString();
    si.networkName = m_settings.s("networkName").toStdString();
    si.eventName = m_settings.s("eventName").toStdString();
    si.language = m.audioLanguage;
    si.serviceId = uint16_t(m_settings.i("serviceId"));
    si.lcn = uint16_t(m_settings.i("lcn"));
    si.originalNetworkId = uint16_t(m_settings.i("onid"));
    si.transportStreamId = uint16_t(m_settings.i("tsid"));
    si.networkId = uint16_t(m_settings.i("networkId"));
    const bool hd = m.width >= 1280;
    switch (m.videoCodec) {
    case VideoCodec::Mpeg2:
        si.serviceType = hd ? 0x11 : 0x01;
        break;
    case VideoCodec::H264:
        si.serviceType = hd ? 0x19 : 0x16;
        break;
    case VideoCodec::Hevc:
        si.serviceType = 0x1F;
        break;
    }
    si.t2 = t.mod.standard == Standard::DvbT2;
    si.satellite = isSatellite(t.mod.standard);
    si.s2 = t.mod.standard == Standard::DvbS2;
    if (si.satellite) {
        si.satFrequencyKHz = uint32_t(std::llround(frequencyHz() / 1e3));
        si.orbitalPosition = 0;
        si.orbitalEast = true;
        si.polarization = 0;
        si.symbolRate = uint32_t(std::llround(m_settings.d("symbolRateKs") * 1e3));
        si.satRollOff = t.mod.dvbs2.rollOff;
        // descriptor codes
        static const int sFec[5] = { 1, 2, 3, 4, 5 };                         // 1/2 .. 7/8
        static const int s2Fec[11] = { 0, 0, 0, 1, 7, 2, 3, 8, 4, 6, 9 };     // 1/4 .. 9/10
        if (si.s2) {
            si.satFecInner = s2Fec[std::clamp(t.mod.dvbs2.codeRate, 0, 10)];
            static const int mt[4] = { 1, 2, 0, 0 }; // QPSK, 8PSK, APSK: auto
            si.satModulationType = mt[std::clamp(t.mod.dvbs2.constellation, 0, 3)];
        } else {
            si.satFecInner = sFec[std::clamp(t.mod.dvbs.codeRate, 0, 4)];
            si.satModulationType = 1;
        }
    }
    si.frequencyHz = uint32_t(std::llround(std::min(4.2e9, std::max(0.0, frequencyHz()))));
    si.bandwidthHz = t.mod.bandwidthHz;
    si.dvbtConstellation = t.mod.dvbt.constellation;
    si.dvbtCodeRate = t.mod.dvbt.codeRate;
    si.dvbtGuard = t.mod.dvbt.guard;
    si.dvbtMode = t.mod.dvbt.fft;
    si.t2Fft = t.mod.dvbt2.fft;
    si.t2Guard = t.mod.dvbt2.guard;
    si.cellId = uint16_t(t.mod.dvbt.cellId);
    if (si.t2)
        si.cellId = 0;
    // local time offset for the TOT
    const QDateTime now = QDateTime::currentDateTime();
    const QTimeZone tz = QTimeZone::systemTimeZone();
    si.utcOffsetMinutes = tz.offsetFromUtc(now) / 60;
    const QTimeZone::OffsetData next = tz.nextTransition(now);
    if (next.atUtc.isValid()) {
        si.nextOffsetChangeUtc = next.atUtc.toSecsSinceEpoch();
        si.nextUtcOffsetMinutes = next.offsetFromUtc / 60;
    } else {
        si.nextOffsetChangeUtc = 0;
        si.nextUtcOffsetMinutes = si.utcOffsetMinutes;
    }
    si.countryCode = "FRA";

    t.output = OutputMode(m_settings.i("outputMode"));
    t.hackrfSerial = m_settings.s("hackrfSerial").toStdString();
    t.limeSerial = m_settings.s("limeSerial").toStdString();
    t.bladerfSerial = m_settings.s("bladerfSerial").toStdString();
    t.pluto = plutoTarget();
    t.frequencyHz = uint64_t(std::llround(std::max(0.0, radioFrequencyHz())));
    t.txGainDb = radio() == OutputMode::Pluto
                     ? std::clamp(m_settings.d("plutoGainDb"), PlutoSink::kMinGainDb, PlutoSink::kMaxGainDb)
                 : radio() == OutputMode::Lime ? std::clamp(m_settings.d("limeGainDb"), 0.0, 73.0)
                 : radio() == OutputMode::BladeRf
                     ? std::clamp(m_settings.d("bladerfGainDb"), 0.0, BladeRfSink::kMaxGainDb)
                                               : double(std::clamp(m_settings.i("txGain"), 0, 47));
    t.ampEnabled = m_settings.b("ampEnabled");
    t.backoffDb = isAnalog(t.mod.standard) ? m_settings.d("anaBackoffDb") : m_settings.d("backoffDb");
    t.iqFilePath = m_settings.s("iqFilePath").toStdString();
    return t;
}

void AppController::recompute()
{
    const ModulatorConfig c = buildModConfig();
    const ModulatorInfo info = computeModulatorInfo(c);
    QVariantMap m;
    m["valid"] = info.valid;
    m["error"] = engineText(info.error);
    m["summary"] = QString::fromStdString(info.summary);
    m["tsBitrate"] = info.tsBitrate;
    m["sampleRate"] = info.sampleRate;
    m["centreOffset"] = info.centreOffsetHz;
    m["occupiedBandwidth"] = info.occupiedBandwidth;
    m["frameMs"] = info.frameDurationMs;
    m["dataSymbols"] = info.dataSymbols;
    m["fecBlocks"] = info.fecBlocks;
    m["tiBlocks"] = info.tiBlocks;
    m["maxFecBlocks"] = info.maxFecBlocks;
    m["maxDataSymbols"] = info.maxDataSymbols;
    m["tsBitrateText"] = formatRate(info.tsBitrate);
    m["symbolRate"] = info.samplesPerSymbol > 0 ? info.baseSampleRate : 0.0;
    m["samplesPerSymbol"] = info.samplesPerSymbol;
    m["rollOff"] = info.rollOff;
    m_tsBitrate = info.valid ? info.tsBitrate : 0.0;
    m_modInfo = m;
    m_teletext.updateLabel();
    m_teletext.setInfo(teletextInfo(c, info));
    emit modInfoChanged();
}

QVariantList AppController::validPilots() const
{
    QVariantList out;
    for (int p : validT2PilotPatterns(m_settings.i("t2Fft"), m_settings.i("t2Guard")))
        out.push_back(p);
    return out;
}

QVariantList AppController::validGuards() const
{
    QVariantList out;
    for (int g = 0; g < 7; g++)
        if (t2GuardAllowed(m_settings.i("t2Fft"), g))
            out.push_back(g);
    return out;
}

int AppController::videoBitrate() const
{
    if (m_tsBitrate <= 0)
        return 0;
    return MediaPipeline::effectiveVideoBitrate(buildTxConfig().media);
}

int AppController::videoBitrateMax() const
{
    if (m_tsBitrate <= 0)
        return 0;
    return maxVideoBitrate(m_tsBitrate, m_settings.i("audioBitrateKbps") * 1000, digitalTeletext());
}

double AppController::teletextBitrate() const
{
    return m_tsBitrate > 0 ? teletextRate(m_tsBitrate).bitrate() : 0.0;
}

bool AppController::teletextFits() const
{
    return m_tsBitrate <= 0 ||
           maxVideoBitrate(m_tsBitrate, m_settings.i("audioBitrateKbps") * 1000, true) >= kMinVideoBitrate;
}

// What the automatic teletext pages say about the transmission (27
// characters at most for a value of page 102)
TeletextInfo AppController::teletextInfo(const ModulatorConfig& c, const ModulatorInfo& info) const
{
    const std::string version = SDR4ATV_VERSION;
    if (isAnalog(c.standard))
        return analogTeletextInfo(c.analog, version);
    TeletextInfo t;
    t.serviceName = m_settings.s("serviceName").toStdString();
    t.version = version;
    auto add = [&](const char* k, const QString& v) { t.technical.emplace_back(k, v.toStdString()); };
    const QString frequency = QString("%1 MHz").arg(frequencyHz() / 1e6, 0, 'f', 3);
    static const char* const names[] = { "DVB-T", "DVB-T2", "DVB-S", "DVB-S2" };
    static const char* const guards[] = { "1/32", "1/16", "1/8", "1/4" };
    static const char* const ffts[] = { "1K", "2K", "4K", "8K", "16K", "32K" };
    const QString name = names[std::clamp(int(c.standard), 0, 3)];
    add("System", name);
    if (isSatellite(c.standard)) {
        const bool s2 = c.standard == Standard::DvbS2;
        const QString rate = QString("%1 kS/s").arg(m_settings.d("symbolRateKs"), 0, 'f', 0);
        t.mode = (name + " " + rate).toStdString();
        t.frequency = frequency.toStdString();
        add("Frequency", frequency);
        add("Symbols", rate);
        add("Mode", s2 ? QString("%1 %2").arg(s2ConstellationName(c.dvbs2.constellation), s2CodeRateName(c.dvbs2.codeRate))
                       : QString("QPSK %1").arg(dvbtCodeRateName(c.dvbs.codeRate)));
    } else {
        const QString width = c.bandwidthHz < 1e6 ? QString("%1 kHz").arg(c.bandwidthHz / 1e3)
                                                  : QString("%1 MHz").arg(c.bandwidthHz / 1e6);
        t.mode = (name + " " + width).toStdString();
        t.frequency = frequency.toStdString();
        add("Frequency", frequency);
        add("Bandwidth", width);
        if (c.standard == Standard::DvbT) {
            add("Mode", QString("%1 %2 %3 GI %4").arg(c.dvbt.fft ? "8K" : "2K", constellationName(c.dvbt.constellation),
                                                      dvbtCodeRateName(c.dvbt.codeRate),
                                                      guards[std::clamp(c.dvbt.guard, 0, 3)]));
        } else {
            add("Mode", QString("%1%2 %3 %4").arg(ffts[std::clamp(c.dvbt2.fft, 0, 5)], c.dvbt2.extended ? "E" : "",
                                                  constellationName(c.dvbt2.constellation), t2CodeRateName(c.dvbt2.codeRate)));
            add("Guard", QString("%1, PP%2").arg(t2GuardName(c.dvbt2.guard)).arg(c.dvbt2.pilot + 1));
        }
    }
    add("Bitrate", info.valid ? formatRate(info.tsBitrate) : QString("-"));
    static const char* const vcodecs[] = { "MPEG-2", "H.264", "HEVC" };
    static const char* const acodecs[] = { "MP2", "AAC", "AC-3", "E-AC-3" };
    const VideoFormat& f = kFormats[std::clamp(m_settings.i("videoFormat"), 0, int(std::size(kFormats)) - 1)];
    add("Video", QString("%1 %2x%3p%4").arg(vcodecs[std::clamp(m_settings.i("videoCodec"), 0, 2)]).arg(f.w).arg(f.h).arg(f.fps));
    add("Audio", QString("%1 %2 kbit/s").arg(acodecs[std::clamp(m_settings.i("audioCodec"), 0, 3)]).arg(m_settings.i("audioBitrateKbps")));
    add("Teletext", "level 1, EN 300 472");
    return t;
}

QVariantList AppController::validS2Rates() const
{
    QVariantList out;
    for (int r = 0; r < 11; r++)
        if (s2ModcodAllowed(m_settings.i("s2Cons"), r, m_settings.b("s2Short")))
            out.push_back(r);
    return out;
}

QString AppController::formatRate(double bps) const
{
    if (bps >= 1e6)
        return QString("%1 Mbit/s").arg(bps / 1e6, 0, 'f', 3);
    return QString("%1 kbit/s").arg(bps / 1e3, 0, 'f', 1);
}

void AppController::refreshDevices()
{
    m_cameras = Devices::cameras();
    m_audioInputs = Devices::audioInputs();
    if (!m_running) {
        m_hackrfs = Devices::hackrfs(&m_hackrfError);
        m_plutos = Devices::plutos();
        m_limes = Devices::limes(&m_limeError);
    }
    emit devicesChanged();
}

static QString driverTool() { return QCoreApplication::applicationDirPath() + "/sdr4atv-drivers.exe"; }

bool AppController::canInstallDrivers() const { return QFileInfo::exists(driverTool()); }

void AppController::installDrivers()
{
#if !defined(Q_OS_ANDROID)
    QProcess::startDetached(driverTool(), {}); // it says itself how it went
#endif
}

PlutoTarget AppController::plutoTarget(const QString& deviceKey, const QString& addressKey) const
{
    PlutoTarget t;
    const QString device = m_settings.s(deviceKey);
    t.network = device == QLatin1String("network");
    if (t.network)
        t.address = m_settings.s(addressKey).trimmed().toStdString();
    else
        t.usbSerial = device.toStdString();
    return t;
}

// What the link carries, 4 bytes per sample: about 26 to 30 MB/s on the USB
// port of the Pluto, 65 to 70 MB/s on the Gigabit Ethernet port of the Pluto+
constexpr double kMaxUsbRate = 6e6;
constexpr double kMaxNetworkRate = 16.5e6;

bool AppController::linkTooSlow() const
{
    const bool network = m_settings.s("plutoDevice") == QLatin1String("network");
    return pluto() && m_modInfo.value("sampleRate").toDouble() > (network ? kMaxNetworkRate : kMaxUsbRate);
}

QString AppController::linkHint() const
{
    if (!pluto() || !m_modInfo.value("valid").toBool())
        return {};
    const double rate = m_modInfo.value("sampleRate").toDouble();
    const QString speed = QString::number(rate * 4.0 / 1e6, 'f', 0);
    if (rate <= kMaxUsbRate)
        return {};
    if (rate > kMaxNetworkRate)
        return tr("This mode needs %1 MB/s, more than a Pluto or a Pluto+ can receive: the signal will have gaps. Use a HackRF, a LimeSDR or a bladeRF.")
            .arg(speed);
    if (m_settings.s("plutoDevice") == QLatin1String("network"))
        return tr("This mode needs %1 MB/s: only a Pluto+ on Gigabit Ethernet can receive it.").arg(speed);
    if (rate <= 7.6e6)
        return tr("This mode needs %1 MB/s: this is the limit of the USB port, watch the output underruns.").arg(speed);
    return tr("This mode needs %1 MB/s, too fast for USB: use a Pluto+ on Gigabit Ethernet or a HackRF.").arg(speed);
}

void AppController::endPlutoCheck()
{
    m_plutoCheckAbort = true;
    if (m_plutoCheck.joinable())
        m_plutoCheck.join();
    m_plutoCheckAbort = false;
    m_plutoCheckId++;
    if (m_plutoInfo.value("busy").toBool()) {
        m_plutoInfo.clear();
        emit plutoInfoChanged();
    }
}

void AppController::checkPluto(const QString& deviceKey, const QString& addressKey)
{
    if (m_running)
        return;
    endPlutoCheck();
    m_plutoInfo = QVariantMap{ { "busy", true }, { "key", deviceKey } };
    emit plutoInfoChanged();
    m_plutoCheck = std::thread([this, target = plutoTarget(deviceKey, addressKey), key = deviceKey, id = m_plutoCheckId] {
        PlutoInfo info;
        std::string error;
        const bool ok = PlutoDevice::probe(target, info, m_plutoCheckAbort, error);
        if (m_plutoCheckAbort)
            return;
        QVariantMap m{ { "key", key } };
        if (ok) {
            QString model = QString::fromStdString(info.model);
            model.remove(QLatin1String("Analog Devices "));
            m["model"] = model.isEmpty() ? QStringLiteral("Pluto") : model;
            m["firmware"] = info.firmware.empty() ? QStringLiteral("?") : QString::fromStdString(info.firmware);
            m["minHz"] = info.minHz;
            m["maxHz"] = info.maxHz;
        } else {
            m["error"] = engineText(error);
        }
        QMetaObject::invokeMethod(this, [this, m, id] {
            if (id != m_plutoCheckId)
                return;
            m_plutoInfo = m;
            emit plutoInfoChanged();
        }, Qt::QueuedConnection);
    });
}

void AppController::setError(const QString& e)
{
    static const bool debug = qEnvironmentVariableIsSet("SDR4ATV_DEBUG");
    if (debug && !e.isEmpty())
        qWarning("error: %s", qPrintable(e));
    m_lastError = e;
    emit lastErrorChanged();
}

void AppController::clearError() { setError(QString()); }

void AppController::retranslate()
{
    clearError();
    refreshDevices();
    recompute();
    emit languageChanged();
}

void AppController::start()
{
    if (m_running)
        return;
    clearError();
    emit aboutToTransmit();
    recompute();
    if (!m_modInfo.value("valid").toBool()) {
        setError(m_modInfo.value("error").toString());
        return;
    }
    const TxConfig cfg = buildTxConfig();
    if (cfg.media.source == SourceType::File && !QFileInfo::exists(m_settings.s("filePath"))) {
        setError(tr("Choose a video file first."));
        return;
    }
    if (cfg.media.source == SourceType::TsFile && analog()) {
        setError(tr("The TS source is not available in the analogue mode: play the file with the File source."));
        return;
    }
    if (cfg.media.source == SourceType::TsFile && !QFileInfo::exists(m_settings.s("tsPath"))) {
        setError(tr("Choose a .ts file first."));
        return;
    }
    if (cfg.output == OutputMode::HackRf && m_hackrfs.isEmpty()) {
        refreshDevices();
        if (m_hackrfs.isEmpty()) {
#if defined(Q_OS_ANDROID)
            setError(tr("No HackRF found. Plug it in with a USB OTG adapter, then try again."));
#else
            setError(tr("No HackRF found. Check the USB connection and permissions."));
#endif
            return;
        }
    }
    if (cfg.output == OutputMode::Pluto) {
        endPlutoCheck(); // one connection at a time on USB
        if (!cfg.pluto.network && m_plutos.isEmpty()) {
            refreshDevices();
            if (m_plutos.isEmpty()) {
                setError(tr("No Pluto found on USB. Check the cable, or choose the network connection."));
                return;
            }
        }
    }
    if (cfg.output == OutputMode::Lime) {
        std::string missing;
        if (!LimeApi::get(&missing)) {
            setError(engineText(missing));
            return;
        }
    }
    if (cfg.output == OutputMode::BladeRf) {
        std::string missing;
        if (!BladeRfApi::get(&missing)) {
            setError(engineText(missing));
            return;
        }
    }
    if (radioFrequencyHz() < 1e6) {
        setError(tr("The transverter oscillator is above the frequency: nothing left for the radio."));
        return;
    }
    // The file has no header: let the receiver know how to read it back
    if (cfg.output == OutputMode::IqFile) {
        const QString path = m_settings.s("iqFilePath"), read = m_settings.s("rxIqPath");
        if (read.isEmpty() || read == path) {
            m_settings.set("rxIqPath", path);
            m_settings.set("rxIqRateMHz", m_modInfo.value("sampleRate").toDouble() / 1e6);
        }
    }
    std::string err;
    m_running = true;
    updateCameraPreview(); // the transmission needs the camera
    if (!m_engine.start(cfg, err)) {
        m_running = false;
        updateCameraPreview();
        setError(engineText(err));
        return;
    }
    emit runningChanged();
}

void AppController::stop()
{
    if (!m_running)
        return;
    m_engine.stop();
    m_running = false;
    m_spectrum.clear();
    emit spectrumChanged();
    emit runningChanged();
    poll();
    // a little later: the capture of the transmission is released by the
    // event loop
    QTimer::singleShot(300, this, &AppController::updateCameraPreview);
}

QImage AppController::previewImage() const
{
#if defined(SDR4ATV_QT_CAPTURE)
    if (!m_running && m_cameraPreview)
        return m_cameraPreview->image();
#endif
    return {};
}

bool AppController::cameraPreviewAvailable()
{
#if defined(SDR4ATV_QT_CAPTURE)
    return true;
#else
    return false;
#endif
}

void AppController::setCameraPreview(bool on)
{
    if (on == m_cameraPreviewOn || (on && !cameraPreviewAvailable()))
        return;
    m_cameraPreviewOn = on;
    updateCameraPreview();
    emit previewChanged();
}

QString AppController::cameraPreviewStatus() const
{
#if defined(SDR4ATV_QT_CAPTURE)
    if (m_cameraPreview)
        return QString::fromStdString(m_cameraPreview->status());
#endif
    return {};
}

// Starts, restarts or stops the camera preview after a change of its switch,
// of the transmission or of the camera settings.
void AppController::updateCameraPreview()
{
#if defined(SDR4ATV_QT_CAPTURE)
    if (m_settings.i("sourceType") != int(SourceType::Webcam))
        m_cameraPreviewOn = false;
    m_cameraPreview.reset();
    if (m_cameraPreviewOn && !m_running) {
        m_cameraPreview = std::make_unique<CameraPreview>([this] { emit previewChanged(); });
        m_cameraPreview->start(buildTxConfig().media);
    }
    emit previewChanged();
#endif
}

void AppController::poll()
{
    const TxStats s = m_engine.stats();
    QVariantMap m;
    m["onAir"] = s.onAir;
    m["state"] = engineText(m_running ? s.state : std::string("Idle"));
    m["error"] = engineText(s.error);
    m["tsFill"] = s.tsFill;
    m["iqFill"] = s.iqFill;
    m["tsUnderflows"] = qulonglong(s.tsUnderflows);
    m["usbUnderruns"] = qulonglong(s.usbUnderruns);
    m["audioGaps"] = qulonglong(s.audioGaps);
    m["modLoad"] = s.modulatorLoad;
    m["clip"] = s.clipRatio;
    m["secondsOnAir"] = s.secondsOnAir;
    m["encFps"] = s.media.encodedFps;
    m["skippedFrames"] = qulonglong(s.media.skippedFrames);
    m["mediaStatus"] = engineText(s.media.status);
    m["inputBitrate"] = s.media.inputBitrate;
    m["overload"] = s.media.overload;
    m["reencoded"] = m_running && s.media.reencoded; // TS file above the channel
    m["notice"] = engineText(s.notice);
    m["videoBitrate"] = s.media.videoBitrate;
    m_stats = m;
    emit statsChanged();

    static const bool debug = qEnvironmentVariableIsSet("SDR4ATV_DEBUG");
    static int tick = 0;
    if (debug && m_running && (++tick % 5) == 0)
        qInfo("state=%s mod=%.0f%% ts=%.0f%% iq=%.0f%% fps=%.1f skipped=%llu tsUnder=%llu "
              "usbUnder=%llu audioGaps=%llu",
              s.state.c_str(), s.modulatorLoad * 100, s.tsFill * 100, s.iqFill * 100,
              s.media.encodedFps, (unsigned long long)s.media.skippedFrames,
              (unsigned long long)s.tsUnderflows, (unsigned long long)s.usbUnderruns,
              (unsigned long long)s.audioGaps);

    if (m_running) {
        const auto spec = m_engine.spectrum();
        if (!spec.empty()) {
            QList<qreal> l;
            l.reserve(int(spec.size()));
            for (float v : spec)
                l.push_back(v);
            m_spectrum = l;
            emit spectrumChanged();
        }
        if (s.deviceLost) {
            const QString why = engineText(s.notice);
            stop();
            setError(!why.isEmpty() ? why
                                    : tr("The transmitter stopped (disconnected or device error)."));
            return;
        }
        if (!m_engine.running()) {
            const QString e = engineText(s.error);
            stop();
            setError(e.isEmpty() ? tr("Transmission stopped unexpectedly.") : e);
        }
    }
}

} // namespace sdr4atv

namespace sdr4atv {

bool AppController::mobile()
{
#if defined(Q_OS_ANDROID) || defined(Q_OS_IOS)
    return true;
#else
    static const bool forced = qEnvironmentVariableIntValue("SDR4ATV_MOBILE") != 0;
    return forced;
#endif
}

void AppController::landscape(bool on)
{
#if defined(Q_OS_ANDROID)
    android::landscape(on);
#else
    Q_UNUSED(on)
#endif
}

void AppController::trackSafeArea(QWindow* window)
{
    auto set = [this](const QMargins& m) {
        if (m != m_safeArea) {
            m_safeArea = m;
            emit safeAreaChanged();
        }
    };
    if (qEnvironmentVariableIsSet("SDR4ATV_SAFE_TOP")) { // screenshots of the phone layout
        set(QMargins(0, qEnvironmentVariableIntValue("SDR4ATV_SAFE_TOP"), 0, 0));
        return;
    }
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    if (window && mobile()) {
        connect(window, &QWindow::safeAreaMarginsChanged, this, set);
        set(window->safeAreaMargins());
    }
#else
    Q_UNUSED(window)
#endif
}

QString AppController::platformName()
{
#if defined(Q_OS_ANDROID)
    return QStringLiteral("android");
#elif defined(Q_OS_WIN)
    return QStringLiteral("windows");
#elif defined(Q_OS_MACOS)
    return QStringLiteral("macos");
#else
    return QStringLiteral("linux");
#endif
}

QString AppController::displayName(const QString& path) const
{
    if (path.isEmpty())
        return {};
    if (path.startsWith(QLatin1String("content:"))) {
        const QString name = QString::fromStdString(nameOfFile(path.toStdString()));
        if (name != path)
            return name;
        // content://authority/tree/...%2Fname.ts -> name.ts
        const QString decoded = QUrl::fromPercentEncoding(path.toUtf8());
        const int slash = std::max(decoded.lastIndexOf('/'), decoded.lastIndexOf(':'));
        return slash >= 0 ? decoded.mid(slash + 1) : decoded;
    }
    return QFileInfo(path).fileName();
}

} // namespace sdr4atv
