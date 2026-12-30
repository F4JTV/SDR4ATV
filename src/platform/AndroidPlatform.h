// SPDX-License-Identifier: GPL-3.0-or-later
//
// Android services reached through JNI (Java side:
// packaging/android/src/org/sdr4atv/app/SDR4ATVNative.java).
#pragma once

#include <atomic>
#include <string>
#include <vector>

namespace sdr4atv::android {

// File descriptor for a content:// URI (mode "r", "w", "wt"...), -1 on error.
// The caller owns the descriptor.
int openContentFd(const std::string& uri, const char* mode);
// Name of the file behind a content:// URI, empty when unknown.
std::string contentName(const std::string& uri);
// New file in the folder SDR4ATV of the phone's Movies (.ts), Pictures (.png) or
// Download: its content:// URI. Empty before Android 10, or on error.
std::string newPublicFile(const std::string& name);

// Same values in SDR4ATVNative.java
enum class UsbRadio { HackRf = 0, Pluto = 1, RtlSdr = 2, Lime = 3, Airspy = 4, HydraSdr = 5, Fobos = 6 };

struct UsbRadioInfo {
    std::string name;    // /dev/bus/usb/xxx/yyy
    std::string product; // "HackRF One", "PlutoSDR (ADALM-PLUTO)"...
};
std::vector<UsbRadioInfo> listUsbRadios(UsbRadio kind);

// The outcomes of openUsbRadio() other than a file descriptor
enum UsbRadioProblem {
    NoRadio = -1,      // none plugged in
    NoAnswer = -2,     // the permission dialog of Android is still open
    RadioInUse = -3,   // by SDR4ATV itself
    RadioRefused = -4, // by the user, in the dialog
};
// Opens the first radio of this kind that SDR4ATV does not use yet and returns
// its USB file descriptor, owned by the Java side until closeUsbRadio(). The
// first time, Android asks the user: waits for the answer, up to a minute, or
// until abort. Not for the user interface thread.
int openUsbRadio(UsbRadio kind, const std::atomic<bool>& abort);
void closeUsbRadio(int fd);

// Turns the screen to landscape, or gives it back to the position of the phone.
void landscape(bool on);

// Keeps the screen on (while receiving or transmitting).
void keepScreenOn(bool on);

// Points TMPDIR (used by the teletext page writer) at the app cache folder.
void setupEnvironment();

} // namespace sdr4atv::android
