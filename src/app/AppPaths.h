// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QSettings>
#include <QString>

#include <memory>

namespace sdr4atv {

// Where SDR4ATV keeps its settings and data.
//
// Normal installs use the platform default (registry on Windows,
// ~/.config/SDR4ATV/SDR4ATV.conf on Linux, app preferences on Android).
// Portable mode (Windows/Linux zip builds): when a file named "portable.txt"
// or "SDR4ATV.ini" sits next to the executable, the settings are kept in
// SDR4ATV.ini and data files in a "data" folder next to the executable, so
// the program can run from a USB stick without leaving anything behind.
struct AppPaths {
    static bool portable();
    // The program was called HAMTV before 0.9 was published: its settings and
    // teletext pages are taken over at the first start. Theirs stay untouched.
    static void importOldSettings();
    // New QSettings object for the application settings.
    static std::unique_ptr<QSettings> settings();
    // Writable folder for data files (created on demand).
    static QString dataDir();
    // Folder offered by default for IQ recordings.
    static QString recordingsDir();
};

} // namespace sdr4atv
