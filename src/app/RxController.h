// SPDX-License-Identifier: GPL-3.0-or-later
//
// The receiver as the interface sees it (QML singleton "Rx"). The settings are
// those of the application (App.settings, keys "rx...").
#pragma once

#include "../rx/RxEngine.h"
#include "AppController.h"
#include "TeletextReader.h"

#include <QObject>
#include <QPointF>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

namespace sdr4atv {

class RxController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(bool receiving READ receiving NOTIFY statsChanged) // a transport stream comes in
    Q_PROPERTY(QVariantMap stats READ stats NOTIFY statsChanged)
    Q_PROPERTY(QList<qreal> spectrum READ spectrum NOTIFY spectrumChanged)
    Q_PROPERTY(QList<QPointF> points READ points NOTIFY pointsChanged)   // constellation
    Q_PROPERTY(QVariantList carriers READ carriers NOTIFY statsChanged) // [{ hz, symbolRate, snr, selected }]
    Q_PROPERTY(QVariantList programs READ programs NOTIFY statsChanged) // [{ id, name }]
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)
    Q_PROPERTY(QStringList presets READ presets NOTIFY presetsChanged)
    Q_PROPERTY(double frequencyHz READ frequencyHz NOTIFY tuningChanged)           // on the air
    Q_PROPERTY(double radioFrequencyHz READ radioFrequencyHz NOTIFY tuningChanged) // after the converter
    // of the selected radio
    Q_PROPERTY(QVariantList spans READ spans NOTIFY tuningChanged)       // MHz
    Q_PROPERTY(double plannedSpanHz READ plannedSpanHz NOTIFY tuningChanged)
    Q_PROPERTY(QString tuningHint READ tuningHint NOTIFY tuningChanged)  // why it cannot work, or empty
    Q_PROPERTY(bool sharedRadio READ sharedRadio NOTIFY tuningChanged)   // the transmitter uses the same one
    Q_PROPERTY(QVariantList rtlDevices READ rtlDevices NOTIFY devicesChanged)
    Q_PROPERTY(QVariantList airspyDevices READ airspyDevices NOTIFY devicesChanged)
    Q_PROPERTY(QVariantList hydraDevices READ hydraDevices NOTIFY devicesChanged)
    Q_PROPERTY(QVariantList sdrplayDevices READ sdrplayDevices NOTIFY devicesChanged)
    // why there is none: the SDRplay API is not installed, or does not run
    Q_PROPERTY(QString sdrplayError READ sdrplayError NOTIFY devicesChanged)
    Q_PROPERTY(QVariantList fobosDevices READ fobosDevices NOTIFY devicesChanged)
    Q_PROPERTY(QVariantList bladerfDevices READ bladerfDevices NOTIFY devicesChanged)
    Q_PROPERTY(QString bladerfError READ bladerfError NOTIFY devicesChanged) // the library is missing
    Q_PROPERTY(QVariantList audioOutputs READ audioOutputs NOTIFY devicesChanged)
    Q_PROPERTY(sdr4atv::TeletextReader* teletext READ teletext CONSTANT)
    Q_PROPERTY(bool recording READ recording NOTIFY statsChanged)
    Q_PROPERTY(bool recordingIq READ recordingIq NOTIFY statsChanged)

public:
    explicit RxController(AppController* app, QObject* parent = nullptr);
    ~RxController() override;

    bool running() const { return m_running; }
    bool receiving() const { return m_stats.value("stream").toBool(); }
    QVariantMap stats() const { return m_stats; }
    QList<qreal> spectrum() const { return m_spectrum; }
    QList<QPointF> points() const { return m_points; }
    QVariantList carriers() const { return m_carriers; }
    QVariantList programs() const { return m_programs; }
    QString lastError() const { return m_lastError; }
    QStringList presets() const;
    double frequencyHz() const;
    double radioFrequencyHz() const { return toRadio(frequencyHz()); }
    QVariantList spans() const;
    double plannedSpanHz() const;
    QString tuningHint() const;
    bool sharedRadio() const;
    QVariantList rtlDevices() const { return m_rtls; }
    QVariantList airspyDevices() const { return m_airspys; }
    QVariantList hydraDevices() const { return m_hydras; }
    QVariantList sdrplayDevices() const { return m_sdrplays; }
    QString sdrplayError() const { return m_sdrplayError; }
    QVariantList fobosDevices() const { return m_fobos; }
    QVariantList bladerfDevices() const { return m_bladerfs; }
    QString bladerfError() const { return m_bladerfError; }
    QVariantList audioOutputs() const { return m_outputs; }
    bool recording() const { return m_stats.contains("recordingPath"); }
    bool recordingIq() const { return m_stats.contains("iqPath"); }
    TeletextReader* teletext() { return &m_teletext; }
    bool takePicture(PreviewPicture& p) { return m_engine.takePicture(p); }

    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void clearError() { setError({}); }
    Q_INVOKABLE void applyPreset(int index);
    // A click on the spectrum: frequency at the input of the radio. Goes to the
    // middle of the carrier that is there, when one was found.
    Q_INVOKABLE void tuneToRadio(double hz);
    Q_INVOKABLE void selectProgram(int id) { m_engine.selectProgram(id); }
    Q_INVOKABLE void toggleRecording();
    Q_INVOKABLE void toggleIqRecording();
    Q_INVOKABLE void snapshot();
    // Takes the frequency of the signal being received as right, and corrects
    // the oscillator of the radio accordingly
    Q_INVOKABLE void calibrate();
    Q_INVOKABLE void refreshDevices();
    void setShownImage(const QImage& image) { m_shown = image; }
    void retranslate();

signals:
    void runningChanged();
    void statsChanged();
    void spectrumChanged();
    void pointsChanged();
    void lastErrorChanged();
    void presetsChanged();
    void tuningChanged();
    void devicesChanged();
    void message(const QString& text); // short notice: file saved...

private:
    void onSetting(const QString& key);
    void poll();
    void pollSpectrum();
    void setError(const QString& e);
    double toRadio(double hz) const;
    double toAir(double radioHz) const;
    double occupiedHz() const;
    int analogueKind() const; // 0 = digital, 1 = FM, 2 = AM
    RxRadio radio() const { return RxRadio(std::clamp(m_settings.i("rxRadio"), 0, 9)); }
    bool plutoNetwork() const;
    DemodConfig demodConfig() const;
    RxConfig buildConfig() const;
    void applyGain();
    QString fileName(const char* what, const char* extension) const;
    QString placeOf(const QString& path) const;

    AppController* m_app;
    SettingsStore& m_settings;
    RxEngine m_engine;
    TeletextReader m_teletext{ m_engine.teletext() };
    QTimer m_poll, m_fast, m_retune;
    bool m_running = false;
    QVariantMap m_stats;
    double m_startSpan = 0.0; // plannedSpanHz() at the start of the reception
    int m_startKind = 0;      // analogueKind(), same
    QList<qreal> m_spectrum;
    QList<QPointF> m_points;
    QVariantList m_carriers, m_programs, m_rtls, m_airspys, m_hydras, m_sdrplays, m_fobos, m_bladerfs, m_outputs;
    QString m_sdrplayError, m_bladerfError;
    QString m_lastError;
    QImage m_shown;
};

} // namespace sdr4atv
