// SPDX-License-Identifier: GPL-3.0-or-later
#include "AndroidPlatform.h"

#include <QCoreApplication>
#include <QFile>
#include <QtCore/qcoreapplication_platform.h>
#include <QDir>
#include <QJniEnvironment>
#include <QJniObject>
#include <QStandardPaths>

#include <chrono>
#include <thread>

namespace sdr4atv::android {

namespace {
constexpr const char* kClass = "org/sdr4atv/app/SDR4ATVNative";

QJniObject context()
{
    // QAndroidApplication::context() returns a jobject before Qt 6.7 and a
    // QJniObject afterwards: both construct a QJniObject
    return QJniObject(QNativeInterface::QAndroidApplication::context());
}

void clearException()
{
    QJniEnvironment env;
    if (env->ExceptionCheck()) {
        env->ExceptionDescribe();
        env->ExceptionClear();
    }
}
} // namespace

int openContentFd(const std::string& uri, const char* mode)
{
    const QJniObject juri = QJniObject::fromString(QString::fromStdString(uri));
    const QJniObject jmode = QJniObject::fromString(QString::fromLatin1(mode));
    const jint fd = QJniObject::callStaticMethod<jint>(
        kClass, "openContent", "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;)I",
        context().object(), juri.object<jstring>(), jmode.object<jstring>());
    clearException();
    return int(fd);
}

static std::string textFor(const char* method, const std::string& argument)
{
    const QJniObject text = QJniObject::callStaticObjectMethod(
        kClass, method, "(Landroid/content/Context;Ljava/lang/String;)Ljava/lang/String;", context().object(),
        QJniObject::fromString(QString::fromStdString(argument)).object<jstring>());
    clearException();
    return text.isValid() ? text.toString().toStdString() : std::string();
}

std::string contentName(const std::string& uri) { return textFor("contentName", uri); }

std::string newPublicFile(const std::string& name) { return textFor("newPublicFile", name); }

std::vector<UsbRadioInfo> listUsbRadios(UsbRadio kind)
{
    std::vector<UsbRadioInfo> out;
    const QJniObject list = QJniObject::callStaticObjectMethod(
        kClass, "listUsbRadio", "(Landroid/content/Context;I)Ljava/lang/String;", context().object(), jint(kind));
    clearException();
    if (!list.isValid())
        return out;
    // one "name<TAB>product" line per device
    for (const QString& line : list.toString().split('\n', Qt::SkipEmptyParts)) {
        const QStringList f = line.split('\t');
        UsbRadioInfo d;
        d.name = f.value(0).toStdString();
        d.product = f.value(1).toStdString();
        out.push_back(d);
    }
    return out;
}

int openUsbRadio(UsbRadio kind, const std::atomic<bool>& abort)
{
    const auto attempt = [&](bool ask) {
        const jint fd = QJniObject::callStaticMethod<jint>(kClass, "openUsbRadio", "(Landroid/content/Context;IZ)I",
                                                           context().object(), jint(kind), jboolean(ask));
        clearException();
        return int(fd);
    };
    int fd = attempt(true);
    for (int i = 0; i < 300 && fd == NoAnswer && !abort; i++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        fd = attempt(false);
    }
    return fd;
}

void closeUsbRadio(int fd)
{
    QJniObject::callStaticMethod<void>(kClass, "closeUsbRadio", "(I)V", jint(fd));
    clearException();
}

void landscape(bool on)
{
    QJniObject::callStaticMethod<void>(kClass, "landscape", "(Landroid/content/Context;Z)V", context().object(),
                                       jboolean(on));
    clearException();
}

void keepScreenOn(bool on)
{
    QJniObject::callStaticMethod<void>(kClass, "keepScreenOn", "(Landroid/content/Context;Z)V",
                                       context().object(), jboolean(on));
    clearException();
}

void setupEnvironment()
{
    QString tmp = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (tmp.isEmpty())
        tmp = QDir::tempPath();
    QDir().mkpath(tmp);
    qputenv("TMPDIR", QFile::encodeName(tmp));
}

} // namespace sdr4atv::android
