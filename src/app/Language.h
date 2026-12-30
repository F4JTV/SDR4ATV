// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QTranslator>

class QQmlEngine;

namespace sdr4atv {

class AppController;
class RxController;

// Language of the interface: that of the system (French, otherwise English) or
// the one chosen in the settings. Changes at once, without a restart.
class Language : public QObject
{
    Q_OBJECT
public:
    Language(AppController* app, QObject* parent = nullptr);
    // After loading the interface: refresh its texts when the language changes
    void setTargets(QQmlEngine* engine, RxController* rx);

private:
    void apply();

    AppController* m_app;
    RxController* m_rx = nullptr;
    QQmlEngine* m_engine = nullptr;
    QTranslator m_own, m_qt;
    QString m_current;
};

} // namespace sdr4atv
