// SPDX-License-Identifier: GPL-3.0-or-later
#include "RxController.h"
#include "../core/FileIo.h"
#include "../lime/LimeApi.h"
#include "AppPaths.h"
#include "Devices.h"
#include "EngineText.h"
#if defined(Q_OS_ANDROID)
#include "../platform/AndroidPlatform.h"
#endif

#include <QBuffer>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>

#include <algorithm>
#include <cmath>
#include <iterator>

namespace sdr4atv {

namespace {

// Receive presets. loMHz: local oscillator of the LNB (QO-100). spanMHz: 0 =
// automatic, 10 = the whole wideband transponder on the screen.
struct RxPreset {
    const char* name;
    double freqMHz, loMHz;
    int mode;            // RxMode
    double symbolRateKs; // 0 = found by itself, as the width of DVB-T and T2
    double spanMHz;
    bool am = false;     // analogue: AM instead of FM
};
const RxPreset kPresets[] = {
    { QT_TRANSLATE_NOOP("Presets", "QO-100 beacon 10491.50 MHz: DVB-S2, 1.5 MS/s"), 10491.5, 9750, 0, 1500, 0 },
    { QT_TRANSLATE_NOOP("Presets", "QO-100 narrow 10499.25 MHz: DVB-S2, 333 kS/s"), 10499.25, 9750, 0, 333, 0 },
    { QT_TRANSLATE_NOOP("Presets", "QO-100 whole transponder: click a station (10 MHz span)"), 10495.0, 9750, 0, 0, 10 },
    { QT_TRANSLATE_NOOP("Presets", "HamTV from the ISS 2395 MHz: DVB-S, 2 MS/s"), 2395.0, 0, 1, 2000, 0 },
    { QT_TRANSLATE_NOOP("Presets", "70 cm DATV 437 MHz: DVB-S/S2, any symbol rate"), 437.0, 0, 0, 0, 0 },
    { QT_TRANSLATE_NOOP("Presets", "70 cm DATV 437 MHz: DVB-S/S2, 333 kS/s"), 437.0, 0, 0, 333, 0 },
    { QT_TRANSLATE_NOOP("Presets", "70 cm DATV 437 MHz: DVB-S/S2, 1 MS/s"), 437.0, 0, 0, 1000, 0 },
    { QT_TRANSLATE_NOOP("Presets", "70 cm DATV 437 MHz: DVB-T/T2, any width"), 437.0, 0, 3, 0, 0 },
    { QT_TRANSLATE_NOOP("Presets", "23 cm DATV 1255 MHz: DVB-S/S2, any symbol rate"), 1255.0, 0, 0, 0, 0 },
    { QT_TRANSLATE_NOOP("Presets", "23 cm DATV 1280 MHz: DVB-S/S2, 2 MS/s"), 1280.0, 0, 0, 2000, 0 },
    { QT_TRANSLATE_NOOP("Presets", "23 cm DATV 1255 MHz: DVB-T/T2, any width"), 1255.0, 0, 3, 0, 0 },
    { QT_TRANSLATE_NOOP("Presets", "13 cm DATV 2380 MHz: DVB-S/S2, 2 MS/s"), 2380.0, 0, 0, 2000, 0 },
    { QT_TRANSLATE_NOOP("Presets", "70 cm ATV 434.25 MHz: AM, PAL"), 434.25, 0, 4, 0, 0, true },
    { QT_TRANSLATE_NOOP("Presets", "23 cm ATV 1280 MHz: FM, PAL"), 1280.0, 0, 4, 0, 0 },
    { QT_TRANSLATE_NOOP("Presets", "13 cm ATV 2380 MHz: FM, PAL"), 2380.0, 0, 4, 0, 0 },
};

} // namespace

RxController::RxController(AppController* app, QObject* parent)
    : QObject(parent), m_app(app), m_settings(app->settings())
{
    connect(&m_settings, &SettingsStore::changed, this, &RxController::onSetting);
    m_poll.setInterval(200);
    connect(&m_poll, &QTimer::timeout, this, &RxController::poll);
    m_poll.start();
    m_fast.setInterval(40);
    connect(&m_fast, &QTimer::timeout, this, &RxController::pollSpectrum);
    // several settings change together (presets): act once
    m_retune.setSingleShot(true);
    m_retune.setInterval(0);
    connect(&m_retune, &QTimer::timeout, this, [this] {
        const double rate = m_stats.value("sampleRate").toDouble(), wanted = plannedSpanHz();
        const double usable = RxEngine::caps(radio(), plutoNetwork()).usable;
        // too wide for the sample rate in use; or another kind of signal, which
        // has a sample rate of its own
        const bool wider = occupiedHz() > rate * usable && wanted > rate * 1.01 && wanted > m_startSpan * 1.01;
        const bool other = analogueKind() != m_startKind && std::fabs(wanted - rate) > rate * 0.01;
        if (m_running && radio() != RxRadio::IqFile && rate > 0.0 && (analogueKind() ? other : other || wider)) {
            stop();
            start();
        } else if (m_running) {
            m_engine.setDemod(demodConfig());
            m_engine.setSignal(radioFrequencyHz());
        }
        emit tuningChanged();
    });
    // The transmitter decides the sample rate of a shared radio: it has to be
    // enough for the signal being received
    connect(app, &AppController::aboutToTransmit, this, [this] {
        const double occupied = occupiedHz();
        double rate = analogueKind() ? plannedSpanHz() : occupied > 0.0 ? occupied * 2.6 : 2e6;
        if (radio() == RxRadio::Lime || radio() == RxRadio::BladeRf) // USB 3 carries the span that was asked for as well
            rate = std::max(rate, m_settings.d("rxSpanMHz") * 1e6);
        m_app->setMinimumRate(sharedRadio() && m_running ? rate : 0.0);
    });
#if defined(Q_OS_ANDROID)
    const auto keepScreenOn = [this] { android::keepScreenOn(m_running || m_app->running()); };
    connect(this, &RxController::runningChanged, this, keepScreenOn);
    connect(app, &AppController::runningChanged, this, keepScreenOn);
    // a radio plugged in: Android shows its dialog over SDR4ATV, then SDR4ATV again
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState s) {
        if (s == Qt::ApplicationActive) {
            m_app->refreshDevices();
            refreshDevices();
        }
    });
#endif
    m_engine.setVolume(m_settings.d("rxVolume"));
    m_engine.setMuted(m_settings.b("rxMuted"));
    refreshDevices();
}

RxController::~RxController() { m_engine.stop(); }

// -------------------------------------------------------------------- tuning

double RxController::frequencyHz() const { return m_settings.d("rxFreqMHz") * 1e6; }

// Below the oscillator, the converter turns the spectrum around: the receivers
// find that out by themselves.
double RxController::toRadio(double hz) const { return std::fabs(hz - m_settings.d("rxLoMHz") * 1e6); }

double RxController::toAir(double radioHz) const
{
    const double lo = m_settings.d("rxLoMHz") * 1e6;
    return frequencyHz() >= lo ? lo + radioHz : lo - radioHz;
}

double RxController::occupiedHz() const { return demodConfig().occupiedHz(); }

int RxController::analogueKind() const
{
    const DemodConfig d = demodConfig();
    return d.mode != RxMode::Analogue ? 0 : d.am ? 2 : 1;
}

bool RxController::plutoNetwork() const { return m_settings.s("rxPlutoDevice") == QLatin1String("network"); }

QVariantList RxController::spans() const
{
    QVariantList l;
    for (double r : RxEngine::caps(radio(), plutoNetwork()).rates)
        l.push_back(r / 1e6);
    return l;
}

double RxController::plannedSpanHz() const
{
    if (radio() == RxRadio::IqFile)
        return m_settings.d("rxIqRateMHz") * 1e6;
    return RxEngine::plan(RxEngine::caps(radio(), plutoNetwork()), radioFrequencyHz(), demodConfig(),
                          m_settings.d("rxSpanMHz") * 1e6)
        .rate;
}

QString RxController::tuningHint() const
{
    const RxRadioCaps& c = RxEngine::caps(radio(), plutoNetwork());
    if (radio() == RxRadio::IqFile)
        return {};
    const double f = radioFrequencyHz();
    if (f < c.minHz || f > c.maxHz)
        return tr("This radio receives from %1 to %2 MHz: a converter or another radio is needed for %3 MHz.")
            .arg(c.minHz / 1e6, 0, 'f', 0)
            .arg(c.maxHz / 1e6, 0, 'f', 0)
            .arg(f / 1e6, 0, 'f', 3);
    // while receiving, the span of this very radio (Airspy R2 or Mini)
    const double used = m_running ? m_stats.value("sampleRate").toDouble() : 0.0;
    const double span = used > 0.0 ? used : plannedSpanHz();
    if (const int kind = analogueKind()) {
        const RxEngine::AnalogueReach reach = RxEngine::analogueReach(c, demodConfig(), span);
        if (reach.sound)
            return {};
        QString text = reach.colour ? tr("The span of %1 MHz is not wide enough for the sound: picture only.").arg(span / 1e6)
                                    : tr("The span of %1 MHz only gives a black-and-white picture, without sound.").arg(span / 1e6);
        if (kind == 1 && span < 7e6)
            text += QLatin1Char(' ') + tr("The station has to transmit with a small deviation, 4 MHz/V.");
        return text;
    }
    if (occupiedHz() > span * c.usable)
        return tr("This signal is too wide for the radio or for the chosen span (%1 MHz).").arg(span / 1e6);
    return {};
}

bool RxController::sharedRadio() const
{
    const OutputMode tx = m_app->radio();
    if (radio() == RxRadio::Pluto && tx == OutputMode::Pluto) {
        const QString a = m_settings.s("rxPlutoDevice"), b = m_settings.s("plutoDevice");
        const bool netA = a == QLatin1String("network"), netB = b == QLatin1String("network");
        if (netA != netB)
            return false;
        return netA ? m_settings.s("rxPlutoAddress").trimmed() == m_settings.s("plutoAddress").trimmed()
                    : a.isEmpty() || b.isEmpty() || a == b;
    }
    if (radio() == RxRadio::Lime && tx == OutputMode::Lime) {
        const QString a = m_settings.s("rxLimeSerial"), b = m_settings.s("limeSerial");
        return a.isEmpty() || b.isEmpty() || a == b;
    }
    if (radio() == RxRadio::BladeRf && tx == OutputMode::BladeRf) {
        const QString a = m_settings.s("rxBladerfSerial"), b = m_settings.s("bladerfSerial");
        return a.isEmpty() || b.isEmpty() || a == b;
    }
    return false;
}

QStringList RxController::presets() const
{
    QStringList l;
    for (const auto& p : kPresets)
        l << QCoreApplication::translate("Presets", p.name);
    return l;
}

void RxController::applyPreset(int index)
{
    if (index < 0 || index >= int(std::size(kPresets)))
        return;
    const RxPreset& p = kPresets[index];
    const bool newSpan = m_settings.d("rxSpanMHz") != p.spanMHz;
    m_settings.set("rxLoMHz", p.loMHz);
    m_settings.set("rxFreqMHz", p.freqMHz);
    m_settings.set("rxMode", p.mode);
    m_settings.set("rxAnaSystem", p.am ? 0 : 2);
    m_settings.set("rxAnaSoundMHz", 0.0);
    m_settings.set("rxSymbolRateKs", p.symbolRateKs);
    m_settings.set("rxWidthMHz", 0.0);
    m_settings.set("rxRollOff", 0.0);
    m_settings.set("rxScrambling", -1);
    m_settings.set("rxSpanMHz", p.spanMHz);
    if (m_running && newSpan) { // another sample rate: start again
        stop();
        start();
    }
}

void RxController::tuneToRadio(double hz)
{
    if (const int kind = analogueKind()) {
        double at = hz;
        if (kind == 2 && !m_spectrum.isEmpty()) { // the vision carrier is the strongest line around
            const double width = m_stats.value("sampleRate").toDouble() / double(m_spectrum.size());
            const double low = m_stats.value("centreHz").toDouble() - width * double(m_spectrum.size()) / 2.0;
            const int from = std::max(0, int((hz - 0.4e6 - low) / width));
            const int to = std::min(int(m_spectrum.size()), int((hz + 0.4e6 - low) / width) + 1);
            if (from < to)
                at = low + (double(std::max_element(m_spectrum.begin() + from, m_spectrum.begin() + to) - m_spectrum.begin()) + 0.5) * width;
        }
        const double step = kind == 1 ? 1e5 : 1e3;
        m_settings.set("rxFreqMHz", std::round(toAir(at) / step) * step / 1e6);
        return;
    }
    double best = 0.0, distance = 1e12, rate = 0.0;
    for (const QVariant& v : std::as_const(m_carriers)) {
        const QVariantMap c = v.toMap();
        const double d = std::fabs(c.value("hz").toDouble() - hz);
        if (d < std::max(20e3, c.value("symbolRate").toDouble() * 0.7) && d < distance) {
            distance = d;
            best = c.value("hz").toDouble();
            rate = c.value("symbolRate").toDouble();
        }
    }
    // the station that is clicked rarely has the symbol rate, or the width, of
    // the previous one
    const bool terrestrial = demodConfig().mode == RxMode::Terrestrial;
    const QString key = terrestrial ? QStringLiteral("rxWidthMHz") : QStringLiteral("rxSymbolRateKs");
    const double known = m_settings.d(key) * (terrestrial ? 1e6 : 1e3);
    if (best > 0.0 && known > 0.0 && rate > 0.0 && std::fabs(rate - known) > 0.15 * known)
        m_settings.set(key, 0.0);
    m_settings.set("rxFreqMHz", std::round(toAir(best > 0.0 ? best : hz) / 1e3) / 1e3);
}

// ------------------------------------------------------------------- control

DemodConfig RxController::demodConfig() const
{
    DemodConfig d;
    d.mode = RxMode(std::clamp(m_settings.i("rxMode"), 0, 4));
    d.am = m_settings.i("rxAnaSystem") == 0;
    d.soundHz = m_settings.d("rxAnaSoundMHz") * 1e6;
    d.mirrored = frequencyHz() < m_settings.d("rxLoMHz") * 1e6;
    d.symbolRate = m_settings.d("rxSymbolRateKs") * 1e3;
    d.widthHz = m_settings.d("rxWidthMHz") * 1e6;
    d.rollOff = m_settings.d("rxRollOff");
    d.plScrambling = m_settings.i("rxScrambling");
    d.streamId = m_settings.i("rxStreamId");
    return d;
}

RxConfig RxController::buildConfig() const
{
    RxConfig c;
    c.radio = radio();
    c.ppm = m_settings.d("rxPpm");
    c.biasTee = m_settings.b("rxBiasTee");
    switch (c.radio) {
    case RxRadio::HackRf:
        c.serial = m_settings.s("rxHackrfSerial").toStdString();
        c.gainDb = m_settings.d("rxHackrfLna");
        c.gain2Db = m_settings.d("rxHackrfVga");
        c.amp = m_settings.b("rxHackrfAmp");
        break;
    case RxRadio::Pluto:
        c.pluto.network = plutoNetwork();
        if (c.pluto.network)
            c.pluto.address = m_settings.s("rxPlutoAddress").trimmed().toStdString();
        else
            c.pluto.usbSerial = m_settings.s("rxPlutoDevice").toStdString();
        c.gainDb = m_settings.d("rxPlutoGain");
        c.agc = m_settings.b("rxPlutoAgc");
        break;
    case RxRadio::Lime:
        c.serial = m_settings.s("rxLimeSerial").toStdString();
        c.gainDb = m_settings.d("rxLimeGain");
        c.limeAntenna = m_settings.i("rxLimeAntenna");
        break;
    case RxRadio::RtlSdr:
        c.serial = m_settings.s("rxRtlSerial").toStdString();
        c.gainDb = m_settings.d("rxRtlGain");
        c.agc = m_settings.b("rxRtlAgc");
        break;
    case RxRadio::Airspy:
        c.serial = m_settings.s("rxAirspySerial").toStdString();
        c.gainDb = m_settings.d("rxAirspyGain");
        c.gain2Db = m_settings.b("rxAirspySensitive");
        break;
    case RxRadio::HydraSdr:
        c.serial = m_settings.s("rxHydraSerial").toStdString();
        c.gainDb = m_settings.d("rxHydraGain");
        c.gain2Db = m_settings.b("rxHydraSensitive");
        c.input = m_settings.i("rxHydraInput");
        break;
    case RxRadio::Sdrplay:
        c.serial = m_settings.s("rxSdrplaySerial").toStdString();
        c.gainDb = m_settings.d("rxSdrplayGain");
        c.gain2Db = m_settings.d("rxSdrplayLna");
        c.agc = m_settings.b("rxSdrplayAgc");
        c.input = m_settings.i("rxSdrplayInput");
        c.notches = m_settings.b("rxSdrplayFilters");
        break;
    case RxRadio::Fobos:
        c.serial = m_settings.s("rxFobosSerial").toStdString();
        c.gainDb = m_settings.d("rxFobosGain");
        c.gain2Db = m_settings.d("rxFobosLna");
        break;
    case RxRadio::BladeRf:
        c.serial = m_settings.s("rxBladerfSerial").toStdString();
        c.gainDb = m_settings.d("rxBladerfGain");
        c.agc = m_settings.b("rxBladerfAgc");
        break;
    case RxRadio::IqFile:
        c.filePath = m_settings.s("rxIqPath").toStdString();
        c.fileRate = m_settings.d("rxIqRateMHz") * 1e6;
        c.fileLoop = m_settings.b("rxIqLoop");
        break;
    }
    c.frequencyHz = radioFrequencyHz();
    c.spanHz = m_settings.d("rxSpanMHz") * 1e6;
    c.demod = demodConfig();
    c.audioDevice = m_settings.s("rxAudioDevice").toStdString();
    return c;
}

void RxController::start()
{
    if (m_running)
        return;
    clearError();
    if (radio() == RxRadio::Lime) {
        std::string missing;
        if (!LimeApi::get(&missing)) {
            setError(engineText(missing));
            return;
        }
    }
    m_startSpan = plannedSpanHz();
    m_startKind = analogueKind();
    std::string error;
    if (!m_engine.start(buildConfig(), error)) {
        setError(engineText(error));
        return;
    }
    m_running = true;
    m_fast.start();
    if (m_settings.b("rxUdp"))
        onSetting(QStringLiteral("rxUdp"));
    emit runningChanged();
}

void RxController::stop()
{
    if (!m_running)
        return;
    m_fast.stop();
    m_engine.stop();
    m_running = false;
    m_spectrum.clear();
    m_points.clear();
    m_carriers.clear();
    m_programs.clear();
    m_teletext.update(nullptr);
    m_teletext.setOpen(false);
    emit spectrumChanged();
    emit pointsChanged();
    poll();
    emit runningChanged();
}

void RxController::applyGain()
{
    const RxConfig c = buildConfig();
    m_engine.setGain(c.gainDb, c.gain2Db);
    m_engine.setAmp(c.amp);
    m_engine.setAgc(c.agc);
}

void RxController::onSetting(const QString& key)
{
    if (!key.startsWith(QLatin1String("rx"))) {
        if (key == "outputMode" || key.startsWith(QLatin1String("pluto")) || key == "limeSerial" || key == "bladerfSerial")
            emit tuningChanged(); // sharedRadio
        if (key == "outputMode" && m_app->radio() == OutputMode::BladeRf)
            refreshDevices();
        return;
    }
    if (key == "rxVolume") {
        m_engine.setVolume(m_settings.d(key));
    } else if (key == "rxMuted") {
        m_engine.setMuted(m_settings.b(key));
    } else if (key == "rxUdp" || key == "rxUdpAddress") {
        m_engine.stopUdp();
        std::string error;
        if (m_running && m_settings.b("rxUdp") &&
            !m_engine.startUdp(m_settings.s("rxUdpAddress").trimmed().toStdString(), error))
            setError(engineText(error));
    } else if (key.contains("Gain") || key.contains("Lna") || key.contains("Vga") || key.contains("Amp") ||
               key.contains("Agc") || key.contains("Sensitive")) {
        if (m_running)
            applyGain();
    } else {
        if (key == "rxRadio" && (radio() == RxRadio::Sdrplay || radio() == RxRadio::BladeRf))
            refreshDevices();
        m_retune.start();
    }
}

void RxController::setError(const QString& e)
{
    static const bool debug = qEnvironmentVariableIsSet("SDR4ATV_DEBUG");
    if (debug && !e.isEmpty())
        qWarning("receive error: %s", qPrintable(e));
    if (e == m_lastError)
        return;
    m_lastError = e;
    emit lastErrorChanged();
}

void RxController::refreshDevices()
{
    if (!m_running) {
        m_rtls = Devices::rtlsdrs();
        m_airspys = Devices::airspys();
        m_hydras = Devices::hydras();
        m_fobos = Devices::fobos();
        // only when it is needed: this starts a session with the SDRplay service
        m_sdrplayError.clear();
        m_sdrplays = radio() == RxRadio::Sdrplay ? Devices::sdrplays(&m_sdrplayError) : QVariantList();
    }
    // the same for its library; the transmitter chooses from this list too
    const bool receives = radio() == RxRadio::BladeRf, transmits = m_app->radio() == OutputMode::BladeRf;
    if (!(receives && m_running) && !(transmits && m_app->running())) {
        m_bladerfError.clear();
        m_bladerfs = receives || transmits ? Devices::bladerfs(&m_bladerfError) : QVariantList();
    }
    m_outputs = Devices::audioOutputs();
    emit devicesChanged();
}

void RxController::retranslate()
{
    clearError();
    refreshDevices();
    emit presetsChanged();
    emit tuningChanged();
    poll();
}

// --------------------------------------------------------------------- files

QString RxController::fileName(const char* what, const char* extension) const
{
    const QString name = QString("sdr4atv_%1_%2.%3")
                             .arg(QLatin1String(what), QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss"),
                                  QLatin1String(extension));
#if defined(Q_OS_ANDROID)
    // where the gallery and the file managers see it, from Android 10 on
    if (const std::string uri = android::newPublicFile(name.toStdString()); !uri.empty())
        return QString::fromStdString(uri);
    const QDir dir(AppPaths::recordingsDir());
#else
    const QDir dir(m_settings.s("rxDirectory").isEmpty() ? AppPaths::recordingsDir() : m_settings.s("rxDirectory"));
#endif
    dir.mkpath(".");
    return dir.filePath(name);
}

// "Movies/SDR4ATV/sdr4atv_rx_....ts" for the public files of a phone
QString RxController::placeOf(const QString& path) const
{
    const QString name = QString::fromStdString(nameOfFile(path.toStdString()));
    if (name == path)
        return path;
    const char* folder = name.endsWith(QLatin1String(".ts"))    ? "Movies"
                         : name.endsWith(QLatin1String(".png")) ? "Pictures"
                                                                : "Download";
    return QString("%1/SDR4ATV/%2").arg(QLatin1String(folder), name);
}

void RxController::toggleRecording()
{
    if (recording()) {
        const QString path = m_stats.value("recordingPath").toString();
        m_engine.stopRecording();
        emit message(tr("Saved: %1").arg(placeOf(path)));
    } else {
        std::string error;
        if (!m_engine.startRecording(fileName("rx", "ts").toStdString(), error))
            setError(engineText(error));
    }
    poll();
}

void RxController::toggleIqRecording()
{
    if (recordingIq()) {
        const QString path = m_stats.value("iqPath").toString();
        m_engine.stopIqRecording();
        emit message(tr("Saved: %1").arg(placeOf(path)));
    } else {
        // the centre frequency in the name, as SDR++ does: found again on playback
        const QByteArray what = QString("iq_%1Hz").arg(m_stats.value("centreHz").toDouble(), 0, 'f', 0).toLatin1();
        std::string error;
        if (!m_engine.startIqRecording(fileName(what.constData(), "wav").toStdString(), error))
            setError(engineText(error));
    }
    poll();
}

void RxController::calibrate()
{
    const double tuned = radioFrequencyHz(), offset = m_stats.value("offsetHz").toDouble();
    if (!receiving() || tuned < 1e6)
        return;
    // An oscillator that runs fast makes the signal appear too low
    const bool below = m_settings.d("rxFreqMHz") < m_settings.d("rxLoMHz");
    const double ppm = m_settings.d("rxPpm") - (below ? -offset : offset) / tuned * 1e6;
    stop();
    m_settings.set("rxPpm", std::round(ppm * 10.0) / 10.0);
    start();
    emit message(tr("Oscillator error: %1 ppm").arg(m_settings.d("rxPpm"), 0, 'f', 1));
}

void RxController::snapshot()
{
    if (m_shown.isNull())
        return;
    QBuffer png;
    png.open(QIODevice::WriteOnly);
    const QString path = fileName("picture", "png");
    File file;
    if (m_shown.save(&png, "PNG") && file.open(path.toStdString(), "wb") &&
        file.write(png.data().constData(), size_t(png.size())))
        emit message(tr("Saved: %1").arg(placeOf(path)));
    else
        setError(engineText("Cannot write " + path.toStdString()));
}

// ------------------------------------------------------------------- figures

void RxController::pollSpectrum()
{
    std::vector<float> bins;
    if (!m_engine.spectrum(bins))
        return;
    m_spectrum.clear();
    m_spectrum.reserve(int(bins.size()));
    for (float b : bins)
        m_spectrum.push_back(b);
    emit spectrumChanged();
}

void RxController::poll()
{
    if (!m_running) {
        if (m_stats.value("running").toBool() || m_stats.isEmpty()) {
            m_stats = { { "running", false }, { "state", engineText("Idle") } };
            emit statsChanged();
        }
        return;
    }
    const RxStats s = m_engine.stats();
    const DemodStats& d = s.demod;
    QVariantMap m;
    m["running"] = true;
    m["state"] = engineText(s.state);
    m["notice"] = engineText(s.notice);
    m["sampleRate"] = s.sampleRate;
    m["centreHz"] = s.centreHz;
    m["signalHz"] = s.signalHz;
    m["levelDb"] = s.levelDb;
    m["clip"] = s.clip;
    m["dropped"] = qulonglong(s.dropped);
    m["carrier"] = d.carrier;
    m["timing"] = d.timing;
    m["phase"] = d.phase;
    m["frame"] = d.frame;
    m["fec"] = d.fec;
    m["stream"] = d.stream;
    m["standard"] = QString::fromStdString(d.standard);
    m["modulation"] = engineText(d.modulation);
    m["soundHz"] = d.soundHz;
    m["details"] = engineList(d.details);
    m["note"] = engineText(d.note);
    m["symbolRate"] = d.symbolRate;
    m["widthHz"] = d.widthHz;
    m["occupiedHz"] = d.occupiedHz;
    // against the frequency asked for, in the sense of the air
    const double lo = m_settings.d("rxLoMHz") * 1e6;
    m["offsetHz"] = (s.centreHz + d.offsetHz - s.signalHz) * (frequencyHz() >= lo ? 1.0 : -1.0);
    m["foundHz"] = s.centreHz + d.offsetHz;
    // from there to the middle of what the signal takes, at the radio
    m["middleHz"] = analogueKind() == 2 ? (kAmAtvLow + kAmAtvHigh) / 2.0 * (frequencyHz() >= lo ? 1.0 : -1.0) : 0.0;
    m["mer"] = d.merDb;
    m["margin"] = d.marginDb;
    m["marginKnown"] = d.marginKnown;
    m["ber"] = d.ber;
    m["bitrate"] = d.bitrate;
    m["blocksGood"] = qulonglong(d.blocksGood);
    m["blocksBad"] = qulonglong(d.blocksBad);
    m["cuts"] = qulonglong(d.cuts);
    m["seconds"] = d.secondsLocked;
    m["tsErrors"] = qulonglong(s.ts.discontinuities + s.ts.errored);
    m["tsPackets"] = qulonglong(s.ts.packets);
    m["nullShare"] = s.ts.packets ? double(s.ts.nullPackets) / double(s.ts.packets) : 0.0;
    m["video"] = QString::fromStdString(s.player.video);
    m["audio"] = QString::fromStdString(s.player.audio);
    m["pictures"] = qulonglong(s.player.pictures);
    m["videoErrors"] = qulonglong(s.player.videoErrors);
    m["soundGaps"] = qulonglong(s.player.soundGaps);
    m["soundLevel"] = s.player.level;
    m["soundReserve"] = s.player.delay;
    m["audioError"] = engineText(s.player.audioError);
    m["programId"] = s.programId;
    m["udp"] = s.udp;
    if (!s.recordingPath.empty()) {
        m["recordingPath"] = QString::fromStdString(s.recordingPath);
        m["recordedBytes"] = qulonglong(s.recordedBytes);
    }
    if (!s.iqPath.empty()) {
        m["iqPath"] = QString::fromStdString(s.iqPath);
        m["iqBytes"] = qulonglong(s.iqBytes);
    }
    m_programs.clear();
    for (const auto& p : s.programs) {
        const QString name = QString::fromStdString(p.name);
        m_programs.push_back(QVariantMap{ { "id", p.id }, { "name", name.isEmpty() ? tr("Programme %1").arg(p.id) : name } });
        if (p.id == s.programId) {
            m["service"] = name;
            m["provider"] = QString::fromStdString(p.provider);
        }
    }
    const auto shown = std::find_if(s.programs.begin(), s.programs.end(), [&](const TsProgram& p) { return p.id == s.programId; });
    m_teletext.update(shown == s.programs.end() ? nullptr : &*shown);
    m["teletextPages"] = m_teletext.pageCount();
    m_carriers.clear();
    for (const auto& c : d.carriers)
        m_carriers.push_back(QVariantMap{ { "hz", s.centreHz + c.offsetHz },
                                          { "symbolRate", c.symbolRate },
                                          { "snr", c.snrDb },
                                          { "selected", c.selected } });
    m_points.clear();
    m_points.reserve(int(d.points.size()));
    for (const auto& p : d.points)
        m_points.push_back(QPointF(p.real(), p.imag()));
    const bool span = m["sampleRate"] != m_stats["sampleRate"];
    m_stats = m;
    if (span)
        emit tuningChanged();
    emit statsChanged();
    emit pointsChanged();

    static const bool debug = qEnvironmentVariableIsSet("SDR4ATV_DEBUG");
    static int tick = 0;
    if (debug && (++tick % 5) == 0)
        qInfo("rx: %s, %.3f Msps, level %.0f dB, %s %s %.1f k offset %.0f Hz MER %.1f margin %.1f, blocks %llu/%llu, "
              "%.0f kbit/s, ts errors %llu, '%s' %s %s, pictures %llu errors %llu, sound gaps %llu reserve %.2f s, dropped %llu %s",
              s.state.c_str(), s.sampleRate / 1e6, s.levelDb, d.standard.c_str(), d.modulation.c_str(), (d.widthHz > 0.0 ? d.widthHz : d.symbolRate) / 1e3,
              m["offsetHz"].toDouble(), d.merDb, d.marginDb, (unsigned long long)d.blocksGood,
              (unsigned long long)d.blocksBad, d.bitrate / 1e3, (unsigned long long)(s.ts.discontinuities + s.ts.errored),
              qPrintable(m["service"].toString()), s.player.video.c_str(), s.player.audio.c_str(),
              (unsigned long long)s.player.pictures, (unsigned long long)s.player.videoErrors,
              (unsigned long long)s.player.soundGaps, s.player.delay, (unsigned long long)s.dropped, s.notice.c_str());

    if (!m_engine.running()) {
        const QString why = engineText(s.error);
        stop();
        setError(why.isEmpty() ? tr("The reception stopped unexpectedly.") : why);
    }
}

} // namespace sdr4atv
