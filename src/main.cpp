// SPDX-License-Identifier: GPL-3.0-or-later
//
// SDR4ATV - amateur television (DATV and ATV) receiver and transmitter for
// HackRF, ADALM-Pluto, Pluto+, LimeSDR, bladeRF and several receivers.
#include "app/AppController.h"
#include "app/AppPaths.h"
#include "app/Language.h"
#include "app/PreviewItem.h"
#include "app/RxController.h"
#include "app/RxSpectrumItem.h"
#include "app/SpectrumItem.h"
#include "app/TeletextReader.h"
#include "app/TeletextView.h"
#include "app/VideoItem.h"
#include "media/FfmpegUtil.h"
#if defined(Q_OS_ANDROID)
#include "platform/AndroidPlatform.h"
#endif

#include <QGuiApplication>
#include <QIcon>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPalette>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QJsonDocument>
#include <QQuickWindow>
#include <QTimer>

#include <clocale>
#include <cstdio>

using namespace sdr4atv;

static void applyDarkPalette()
{
    QPalette p;
    const QColor window(26, 30, 36), base(18, 21, 26), text(230, 232, 235), dim(139, 146, 158);
    const QColor accent(79, 195, 247);
    p.setColor(QPalette::Window, window);
    p.setColor(QPalette::WindowText, text);
    p.setColor(QPalette::Base, base);
    p.setColor(QPalette::AlternateBase, window);
    p.setColor(QPalette::ToolTipBase, base);
    p.setColor(QPalette::ToolTipText, text);
    p.setColor(QPalette::Text, text);
    p.setColor(QPalette::PlaceholderText, dim);
    p.setColor(QPalette::Button, QColor(38, 43, 51));
    p.setColor(QPalette::ButtonText, text);
    p.setColor(QPalette::BrightText, Qt::white);
    p.setColor(QPalette::Highlight, accent);
    p.setColor(QPalette::HighlightedText, QColor(10, 12, 16));
    p.setColor(QPalette::Light, QColor(60, 66, 78));
    p.setColor(QPalette::Midlight, QColor(48, 54, 64));
    p.setColor(QPalette::Mid, QColor(34, 38, 46));
    p.setColor(QPalette::Dark, QColor(14, 16, 20));
    p.setColor(QPalette::Shadow, Qt::black);
    p.setColor(QPalette::Disabled, QPalette::Text, dim.darker(130));
    p.setColor(QPalette::Disabled, QPalette::ButtonText, dim.darker(130));
    p.setColor(QPalette::Disabled, QPalette::WindowText, dim.darker(130));
    QGuiApplication::setPalette(p);
}

int main(int argc, char* argv[])
{
    QGuiApplication app(argc, argv);
    // Qt sets the C library to the user's locale. FFmpeg, x264 and x265 read
    // and write their options as text: with a decimal comma ("0,1") the
    // multiplexer refuses to start.
    std::setlocale(LC_NUMERIC, "C");
    QGuiApplication::setOrganizationName("SDR4ATV");
    QGuiApplication::setApplicationName("SDR4ATV");
    QGuiApplication::setApplicationVersion(SDR4ATV_VERSION);
    AppPaths::importOldSettings();
    QGuiApplication::setDesktopFileName("sdr4atv");
    QGuiApplication::setWindowIcon(QIcon(":/SDR4ATV/assets/sdr4atv-256.png"));
#if defined(Q_OS_ANDROID)
    android::setupEnvironment();
#endif

    avdevice_register_all();
    av_log_set_level(qEnvironmentVariableIsSet("SDR4ATV_DEBUG") ? AV_LOG_INFO : AV_LOG_QUIET);

    if (AppController::mobile()) {
        QQuickStyle::setStyle("SDR4ATVTouch"); // qrc:/SDR4ATVTouch: large controls for fingers
        QQuickStyle::setFallbackStyle("Fusion");
    } else {
        QQuickStyle::setStyle("Fusion");
    }
    applyDarkPalette();

    AppController controller;
    Language language(&controller);
    RxController receiver(&controller);
    qmlRegisterSingletonInstance("SDR4ATV.Backend", 1, 0, "App", &controller);
    qmlRegisterSingletonInstance("SDR4ATV.Backend", 1, 0, "Rx", &receiver);
    qmlRegisterType<RxSpectrumItem>("SDR4ATV.Backend", 1, 0, "RxSpectrumView");
    qmlRegisterType<ConstellationItem>("SDR4ATV.Backend", 1, 0, "ConstellationView");
    qmlRegisterType<VideoItem>("SDR4ATV.Backend", 1, 0, "VideoView");
    qmlRegisterType<SpectrumItem>("SDR4ATV.Backend", 1, 0, "SpectrumView");
    qmlRegisterType<PreviewItem>("SDR4ATV.Backend", 1, 0, "PreviewView");
    qmlRegisterType<TeletextView>("SDR4ATV.Backend", 1, 0, "TeletextView");
    qmlRegisterType<TeletextReaderView>("SDR4ATV.Backend", 1, 0, "TeletextReaderView");
    qmlRegisterAnonymousType<TeletextReader>("SDR4ATV.Backend", 1);
    qmlRegisterAnonymousType<TeletextEditor>("SDR4ATV.Backend", 1);

    for (const QString& pair : qEnvironmentVariable("SDR4ATV_SET").split(';', Qt::SkipEmptyParts)) {
        const QString key = pair.section('=', 0, 0);
        QVariant value = pair.section('=', 1);
        value.convert(controller.settings().value(key).metaType());
        controller.settings().set(key, value);
    }
    QQmlApplicationEngine engine;
    engine.addImportPath("qrc:/");
    language.setTargets(&engine, &receiver);
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app,
        [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.load(QUrl("qrc:/SDR4ATV/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;
    controller.trackSafeArea(qobject_cast<QWindow*>(engine.rootObjects().value(0)));
    // Developer hooks used for automated checks (no effect in normal use):
    //   SDR4ATV_SCREENSHOT=file.png  save the window after SDR4ATV_SCREENSHOT_DELAY ms and quit
    //   SDR4ATV_AUTOSTART=seconds    start the transmission, stop and quit after N seconds
    //   SDR4ATV_RX_AUTOSTART=1       start the reception too
    //   SDR4ATV_RX_LOG=1             print the figures of both directions every second (JSON)
    //   SDR4ATV_SET=key=value;...    change settings first
    //   SDR4ATV_RX_PRESET=n          load receive preset n first
    //   SDR4ATV_WINDOW=412x900       window size
    //   SDR4ATV_CLICK=x,y[;x,y...]   click there, one point every 300 ms after 700 ms (or x,y@ms)
    //   SDR4ATV_MOBILE=1             phone layout on a computer
    //   SDR4ATV_AMATEUR_PRESET=n     load DATV / ATV preset n first
    //   SDR4ATV_TELETEXT=200         open the teletext editor on this page (created if needed)
    //   SDR4ATV_KEYS=text            type this after the clicks
    //   SDR4ATV_RX_TELETEXT=100      show this received teletext page as soon as there is teletext
    if (qEnvironmentVariableIsSet("SDR4ATV_AMATEUR_PRESET"))
        controller.applyAmateurPreset(qEnvironmentVariableIntValue("SDR4ATV_AMATEUR_PRESET"));
    if (qEnvironmentVariableIsSet("SDR4ATV_RX_PRESET"))
        receiver.applyPreset(qEnvironmentVariableIntValue("SDR4ATV_RX_PRESET"));
    if (qEnvironmentVariableIsSet("SDR4ATV_RX_TELETEXT")) {
        TeletextReader* t = receiver.teletext();
        QObject::connect(t, &TeletextReader::streamChanged, t, [t] {
            if (t->available() && !t->isOpen()) {
                t->setOpen(true);
                t->openPage(qEnvironmentVariable("SDR4ATV_RX_TELETEXT"));
            }
        });
    }
    if (qEnvironmentVariableIntValue("SDR4ATV_RX_LOG")) {
        auto* log = new QTimer(&app);
        QObject::connect(log, &QTimer::timeout, &receiver, [&controller, &receiver] {
            QVariantMap m{ { "rx", receiver.stats() }, { "tx", controller.stats() },
                           { "rxError", receiver.lastError() }, { "txError", controller.lastError() },
                           { "onAir", controller.onAir() }, { "receiving", receiver.receiving() } };
            std::fprintf(stderr, "LOG %s\n", QJsonDocument::fromVariant(m).toJson(QJsonDocument::Compact).constData());
        });
        log->start(1000);
    }
    if (qEnvironmentVariableIntValue("SDR4ATV_RX_AUTOSTART"))
        QTimer::singleShot(400, &receiver, [&receiver] { receiver.start(); });
    if (qEnvironmentVariableIsSet("SDR4ATV_TELETEXT")) {
        controller.teletext()->setOpen(true);
        controller.teletext()->addPage(qEnvironmentVariable("SDR4ATV_TELETEXT"));
    }
    if (auto* w = qobject_cast<QWindow*>(engine.rootObjects().value(0)); w && qEnvironmentVariableIsSet("SDR4ATV_WINDOW")) {
        const QStringList size = qEnvironmentVariable("SDR4ATV_WINDOW").split('x');
        w->resize(size.value(0).toInt(), size.value(1).toInt());
    }
    if (qEnvironmentVariableIsSet("SDR4ATV_CLICK")) {
        int when = 700;
        for (const QString& pt : qEnvironmentVariable("SDR4ATV_CLICK").split(';')) {
            if (pt.contains('@'))
                when = pt.section('@', 1).toInt();
            const QPointF pos(pt.section(',', 0, 0).toDouble(), pt.section('@', 0, 0).section(',', 1, 1).toDouble());
            QTimer::singleShot(when, &app, [&engine, pos] {
                QObject* w = engine.rootObjects().value(0);
                QMouseEvent press(QEvent::MouseButtonPress, pos, pos, pos, Qt::LeftButton, Qt::LeftButton, {});
                QCoreApplication::sendEvent(w, &press);
                QMouseEvent release(QEvent::MouseButtonRelease, pos, pos, pos, Qt::LeftButton, Qt::NoButton, {});
                QCoreApplication::sendEvent(w, &release);
            });
            when += 300;
        }
    }
    if (qEnvironmentVariableIsSet("SDR4ATV_KEYS")) {
        const int clicks = int(qEnvironmentVariable("SDR4ATV_CLICK").split(';', Qt::SkipEmptyParts).size());
        QTimer::singleShot(1000 + 300 * clicks, &app, [&engine] {
            QObject* w = engine.rootObjects().value(0);
            for (const QChar& c : qEnvironmentVariable("SDR4ATV_KEYS")) {
                const int key = c == '\n' ? int(Qt::Key_Return) : c == '\b' ? int(Qt::Key_Backspace) : 0;
                QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier, key ? QString() : QString(c));
                QCoreApplication::sendEvent(w, &press);
                QKeyEvent release(QEvent::KeyRelease, key, Qt::NoModifier, key ? QString() : QString(c));
                QCoreApplication::sendEvent(w, &release);
            }
        });
    }
    const QByteArray shot = qgetenv("SDR4ATV_SCREENSHOT");
    const int autostart = qEnvironmentVariableIntValue("SDR4ATV_AUTOSTART");
    if (autostart > 0) {
        QTimer::singleShot(500, &controller, [&controller] { controller.start(); });
        QTimer::singleShot(500 + autostart * 1000, &app, [&controller] {
            controller.stop();
            if (qEnvironmentVariableIsEmpty("SDR4ATV_SCREENSHOT"))
                QCoreApplication::quit();
        });
    }
    if (!shot.isEmpty()) {
        const int delay = qEnvironmentVariableIsSet("SDR4ATV_SCREENSHOT_DELAY")
                              ? qEnvironmentVariableIntValue("SDR4ATV_SCREENSHOT_DELAY")
                              : 1500;
        QTimer::singleShot(delay, &app, [&engine, shot] {
            if (auto* w = qobject_cast<QQuickWindow*>(engine.rootObjects().value(0)))
                w->grabWindow().save(QString::fromLocal8Bit(shot));
            QCoreApplication::quit();
        });
    }
    const int rc = app.exec();
    receiver.stop();
    controller.stop();
    return rc;
}
