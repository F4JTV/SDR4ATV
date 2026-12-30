// SPDX-License-Identifier: GPL-3.0-or-later
#include "Language.h"
#include "AppController.h"
#include "RxController.h"

#include <QCoreApplication>
#include <QLibraryInfo>
#include <QLocale>
#include <QQmlEngine>

namespace sdr4atv {

Language::Language(AppController* app, QObject* parent) : QObject(parent), m_app(app)
{
    apply();
    connect(&app->settings(), &SettingsStore::changed, this, [this](const QString& key) {
        if (key == QLatin1String("language"))
            apply();
    });
}

void Language::setTargets(QQmlEngine* engine, RxController* rx)
{
    m_engine = engine;
    m_rx = rx;
}

void Language::apply()
{
    QString wanted = m_app->settings().s("language");
    if (wanted.isEmpty())
        wanted = QLocale::system().language() == QLocale::French ? "fr" : "en";
    if (wanted == m_current)
        return;
    m_current = wanted;
    QCoreApplication::removeTranslator(&m_own);
    QCoreApplication::removeTranslator(&m_qt);
    if (wanted != QLatin1String("en") && m_own.load(":/i18n/sdr4atv_" + wanted + ".qm")) {
        // file dialogs and other texts of Qt itself, when they are installed
        if (m_qt.load("qtbase_" + wanted, QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
            QCoreApplication::installTranslator(&m_qt);
        QCoreApplication::installTranslator(&m_own);
    }
    m_app->retranslate();
    if (m_rx)
        m_rx->retranslate();
    if (m_engine)
        m_engine->retranslate();
}

} // namespace sdr4atv
