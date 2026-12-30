// SPDX-License-Identifier: GPL-3.0-or-later
#include "EngineText.h"

#include <QCoreApplication>
#include <QRegularExpression>

#include <vector>

namespace sdr4atv {

namespace {

// %1, %2...: variable parts
const char* const kTexts[] = {
    // states
    QT_TRANSLATE_NOOP("Engine", "Idle"),
    QT_TRANSLATE_NOOP("Engine", "Starting"),
    QT_TRANSLATE_NOOP("Engine", "Stopped"),
    QT_TRANSLATE_NOOP("Engine", "Buffering"),
    QT_TRANSLATE_NOOP("Engine", "On air"),
    QT_TRANSLATE_NOOP("Engine", "Opening the radio"),
    QT_TRANSLATE_NOOP("Engine", "Searching"),
    QT_TRANSLATE_NOOP("Engine", "Signal found"),
    QT_TRANSLATE_NOOP("Engine", "Receiving"),
    // analogue television
    QT_TRANSLATE_NOOP("Engine", "black and white"),
    QT_TRANSLATE_NOOP("Engine", "625 lines"),
    QT_TRANSLATE_NOOP("Engine", "312 lines"),
    QT_TRANSLATE_NOOP("Engine", "not interlaced"),
    // radios
    QT_TRANSLATE_NOOP("Engine", "The HackRF cannot receive and transmit at the same time: choose another radio for one of them"),
    QT_TRANSLATE_NOOP("Engine", "No HackRF found: check the USB connection and the permissions"),
    QT_TRANSLATE_NOOP("Engine", "No HackRF found: plug it in with a USB OTG adapter"),
    QT_TRANSLATE_NOOP("Engine", "Allow SDR4ATV to use the HackRF in the Android dialog, then start again"),
    QT_TRANSLATE_NOOP("Engine", "No RTL-SDR found: plug it in with a USB OTG adapter"),
    QT_TRANSLATE_NOOP("Engine", "Allow SDR4ATV to use the RTL-SDR in the Android dialog, then start again"),
    QT_TRANSLATE_NOOP("Engine", "Cannot open the RTL-SDR: unplug it, plug it in again and close the other apps that use it"),
    QT_TRANSLATE_NOOP("Engine", "No LimeSDR found: plug it in with a USB OTG adapter"),
    QT_TRANSLATE_NOOP("Engine", "Allow SDR4ATV to use the LimeSDR in the Android dialog, then start again"),
    QT_TRANSLATE_NOOP("Engine", "This SDR4ATV app was built without the LimeSuite library, which the LimeSDR needs"),
    QT_TRANSLATE_NOOP("Engine", "Cannot open the HackRF: %1"),
    QT_TRANSLATE_NOOP("Engine", "The HackRF is not open"),
    QT_TRANSLATE_NOOP("Engine", "No RTL-SDR found: check the USB connection and the permissions"),
    QT_TRANSLATE_NOOP("Engine", "The selected RTL-SDR is not connected"),
    QT_TRANSLATE_NOOP("Engine", "Cannot open the RTL-SDR: install its driver in the settings, and close the other programs that use it"),
    QT_TRANSLATE_NOOP("Engine", "Cannot open the RTL-SDR: it is in use by another program, or the USB permissions are missing (see the README)"),
    QT_TRANSLATE_NOOP("Engine", "The RTL-SDR does not take this sample rate"),
    QT_TRANSLATE_NOOP("Engine", "The RTL-SDR does not answer"),
    QT_TRANSLATE_NOOP("Engine", "The tuner of this RTL-SDR does not reach this frequency"),
    QT_TRANSLATE_NOOP("Engine", "No Airspy found: check the USB connection and the permissions"),
    QT_TRANSLATE_NOOP("Engine", "No Airspy found: check the USB connection and the WinUSB driver, and close the other programs that use it"),
    QT_TRANSLATE_NOOP("Engine", "No Airspy found: plug it in with a USB OTG adapter"),
    QT_TRANSLATE_NOOP("Engine", "The selected Airspy is not connected"),
    QT_TRANSLATE_NOOP("Engine", "Allow SDR4ATV to use the Airspy in the Android dialog, then start again"),
    QT_TRANSLATE_NOOP("Engine", "Cannot open the Airspy: unplug it, plug it in again and close the other apps that use it"),
    QT_TRANSLATE_NOOP("Engine", "Cannot open the Airspy: install its driver in the settings, and close the other programs that use it"),
    QT_TRANSLATE_NOOP("Engine", "Cannot open the Airspy: it is in use by another program, or the USB permissions are missing (see the README)"),
    QT_TRANSLATE_NOOP("Engine", "The Airspy does not take this sample rate"),
    QT_TRANSLATE_NOOP("Engine", "The Airspy cannot be tuned to this frequency"),
    QT_TRANSLATE_NOOP("Engine", "The Airspy does not start"),
    QT_TRANSLATE_NOOP("Engine", "No HydraSDR found: check the USB connection and the permissions"),
    QT_TRANSLATE_NOOP("Engine", "No HydraSDR found: check the USB connection and the WinUSB driver, and close the other programs that use it"),
    QT_TRANSLATE_NOOP("Engine", "No HydraSDR found: plug it in with a USB OTG adapter"),
    QT_TRANSLATE_NOOP("Engine", "The selected HydraSDR is not connected"),
    QT_TRANSLATE_NOOP("Engine", "Allow SDR4ATV to use the HydraSDR in the Android dialog, then start again"),
    QT_TRANSLATE_NOOP("Engine", "Cannot open the HydraSDR: unplug it, plug it in again and close the other apps that use it"),
    QT_TRANSLATE_NOOP("Engine", "Cannot open the HydraSDR: install its driver in the settings, and close the other programs that use it"),
    QT_TRANSLATE_NOOP("Engine", "Cannot open the HydraSDR: it is in use by another program, or the USB permissions are missing (see the README)"),
    QT_TRANSLATE_NOOP("Engine", "The HydraSDR does not take this sample rate"),
    QT_TRANSLATE_NOOP("Engine", "The HydraSDR cannot be tuned to this frequency"),
    QT_TRANSLATE_NOOP("Engine", "The HydraSDR does not start"),
    QT_TRANSLATE_NOOP("Engine", "The SDRplay receivers need the SDRplay API, which is free to download: see sdrplay.com"),
    QT_TRANSLATE_NOOP("Engine", "This version of the SDRplay API is too old for SDR4ATV"),
    QT_TRANSLATE_NOOP("Engine", "The SDRplay service does not answer: restart it, or the computer"),
    QT_TRANSLATE_NOOP("Engine", "No SDRplay found: check the USB connection, and close the other programs that use it"),
    QT_TRANSLATE_NOOP("Engine", "The selected SDRplay is not connected, or another program uses it"),
    QT_TRANSLATE_NOOP("Engine", "Another program uses this RSPduo"),
    QT_TRANSLATE_NOOP("Engine", "Cannot open the SDRplay: %1"),
    QT_TRANSLATE_NOOP("Engine", "The SDRplay does not answer"),
    QT_TRANSLATE_NOOP("Engine", "The SDRplay does not start: %1"),
    QT_TRANSLATE_NOOP("Engine", "The input of the SDRplay is overloaded: lower the gain of the preamplifier"),
    QT_TRANSLATE_NOOP("Engine", "No Fobos SDR found: check the USB connection"),
    QT_TRANSLATE_NOOP("Engine", "No Fobos SDR found: plug it in with a USB OTG adapter"),
    QT_TRANSLATE_NOOP("Engine", "This Fobos SDR has the \"agile\" firmware: SDR4ATV needs the standard one of RigExpert"),
    QT_TRANSLATE_NOOP("Engine", "The selected Fobos SDR is not connected"),
    QT_TRANSLATE_NOOP("Engine", "Allow SDR4ATV to use the Fobos SDR in the Android dialog, then start again"),
    QT_TRANSLATE_NOOP("Engine", "Cannot open the Fobos SDR: unplug it, plug it in again and close the other apps that use it"),
    QT_TRANSLATE_NOOP("Engine", "Cannot open the Fobos SDR: install its driver in the settings, and close the other programs that use it"),
    QT_TRANSLATE_NOOP("Engine", "Cannot open the Fobos SDR: it is in use by another program, or the USB permissions are missing (see the README)"),
    QT_TRANSLATE_NOOP("Engine", "The Fobos SDR does not take this sample rate"),
    QT_TRANSLATE_NOOP("Engine", "The Fobos SDR cannot be tuned to this frequency"),
    QT_TRANSLATE_NOOP("Engine", "The Fobos SDR does not start"),
    QT_TRANSLATE_NOOP("Engine", "The bladeRF needs the software of Nuand, which is free to download: see nuand.com"),
    QT_TRANSLATE_NOOP("Engine", "The bladeRF needs its library: install it (Ubuntu, Debian: libbladerf2)"),
    QT_TRANSLATE_NOOP("Engine", "SDR4ATV needs version 2 of the bladeRF library, 2.1 or later"),
    QT_TRANSLATE_NOOP("Engine", "No bladeRF found: check the USB connection, and close the other programs that use it"),
    QT_TRANSLATE_NOOP("Engine", "The selected bladeRF is not connected, or another program uses it"),
    QT_TRANSLATE_NOOP("Engine", "Cannot open the bladeRF: it is in use by another program, or the USB permissions are missing (see the README)"),
    QT_TRANSLATE_NOOP("Engine", "Cannot open the bladeRF: %1"),
    QT_TRANSLATE_NOOP("Engine", "The bladeRF has no FPGA image: install the one of its model, from nuand.com"),
    QT_TRANSLATE_NOOP("Engine", "This bladeRF cannot be tuned to this frequency"),
    QT_TRANSLATE_NOOP("Engine", "The bladeRF does not take this sample rate"),
    QT_TRANSLATE_NOOP("Engine", "The bladeRF does not answer"),
    QT_TRANSLATE_NOOP("Engine", "The bladeRF does not start: %1"),
    QT_TRANSLATE_NOOP("Engine", "This bladeRF has no automatic gain: set the gain yourself"),
    QT_TRANSLATE_NOOP("Engine", "This bladeRF is already transmitting"),
    QT_TRANSLATE_NOOP("Engine", "This bladeRF cannot transmit on this frequency"),
    QT_TRANSLATE_NOOP("Engine", "The bladeRF does not run at this sample rate"),
    QT_TRANSLATE_NOOP("Engine", "The bladeRF stopped: %1"),
    QT_TRANSLATE_NOOP("Engine", "The bladeRF is too slow for this mode on a USB 2 port: use a USB 3 port"),
    QT_TRANSLATE_NOOP("Engine", "This device is not a Pluto (no AD936x transceiver)"),
    QT_TRANSLATE_NOOP("Engine", "This Pluto is already transmitting"),
    QT_TRANSLATE_NOOP("Engine", "This Pluto transmits from %1 to %2, not on %3"),
    QT_TRANSLATE_NOOP("Engine", "This Pluto receives from %1 to %2, not on %3"),
    QT_TRANSLATE_NOOP("Engine", "The Pluto does not take %1 samples per second (%2)"),
    QT_TRANSLATE_NOOP("Engine", "The Pluto runs at %1 samples per second instead of %2"),
    QT_TRANSLATE_NOOP("Engine", "The converter of the Pluto runs at another sample rate (%1)"),
    QT_TRANSLATE_NOOP("Engine", "The firmware of this Pluto has no transmit buffer"),
    QT_TRANSLATE_NOOP("Engine", "The firmware of this Pluto has no receive buffer"),
    QT_TRANSLATE_NOOP("Engine", "Another program is transmitting with this Pluto"),
    QT_TRANSLATE_NOOP("Engine", "Another program is receiving with this Pluto"),
    QT_TRANSLATE_NOOP("Engine", "The Pluto stopped: %1"),
    QT_TRANSLATE_NOOP("Engine", "The link to the Pluto is too slow for this mode: %1 MB/s instead of %2"),
    QT_TRANSLATE_NOOP("Engine", "The link to the Pluto is too slow for this span: reduce it"),
    QT_TRANSLATE_NOOP("Engine", "Pluto not open"),
    QT_TRANSLATE_NOOP("Engine", "No Pluto found on USB"),
    QT_TRANSLATE_NOOP("Engine", "No Pluto found: plug it in with a USB OTG adapter"),
    QT_TRANSLATE_NOOP("Engine", "Allow SDR4ATV to use the Pluto in the Android dialog, then try again"),
    QT_TRANSLATE_NOOP("Engine", "The selected Pluto is not connected"),
    QT_TRANSLATE_NOOP("Engine", "No permission to use the Pluto over USB (udev rule, see the README)"),
    QT_TRANSLATE_NOOP("Engine", "This Pluto has no IIO interface on USB: use its network address instead"),
    QT_TRANSLATE_NOOP("Engine", "The Pluto is in use by another program"),
    QT_TRANSLATE_NOOP("Engine", "Cannot open the Pluto: %1"),
    QT_TRANSLATE_NOOP("Engine", "No free USB pipe on the Pluto"),
    QT_TRANSLATE_NOOP("Engine", "Enter the network address of the Pluto"),
    QT_TRANSLATE_NOOP("Engine", "Unknown network name: %1 (use the IP address of the Pluto)"),
    QT_TRANSLATE_NOOP("Engine", "Unknown network name: %1"),
    QT_TRANSLATE_NOOP("Engine", "No Pluto answers at %1: check the address, the cable and the network"),
    QT_TRANSLATE_NOOP("Engine", "The device does not answer"),
    QT_TRANSLATE_NOOP("Engine", "The device does not take data any more"),
    QT_TRANSLATE_NOOP("Engine", "Connection to the device lost"),
    QT_TRANSLATE_NOOP("Engine", "USB connection lost"),
    QT_TRANSLATE_NOOP("Engine", "Unexpected answer from the device"),
    QT_TRANSLATE_NOOP("Engine", "The device does not describe itself"),
    QT_TRANSLATE_NOOP("Engine", "The LimeSDR needs the LimeSuite library: put LimeSuite.dll beside sdr4atv.exe (see the README)"),
    QT_TRANSLATE_NOOP("Engine", "The LimeSDR needs the LimeSuite library: install it (Ubuntu, Debian: liblimesuite23.11-1)"),
    QT_TRANSLATE_NOOP("Engine", "This version of the LimeSuite library is too old for SDR4ATV"),
    QT_TRANSLATE_NOOP("Engine", "No LimeSDR found: check the USB connection and the permissions"),
    QT_TRANSLATE_NOOP("Engine", "The selected LimeSDR is not connected"),
    QT_TRANSLATE_NOOP("Engine", "Cannot open the LimeSDR: %1"),
    QT_TRANSLATE_NOOP("Engine", "Cannot open the LimeSDR"),
    QT_TRANSLATE_NOOP("Engine", "The LimeSDR does not start: %1"),
    QT_TRANSLATE_NOOP("Engine", "The LimeSDR does not start"),
    QT_TRANSLATE_NOOP("Engine", "The LimeSDR does not take this sample rate: %1"),
    QT_TRANSLATE_NOOP("Engine", "The LimeSDR does not take this sample rate"),
    QT_TRANSLATE_NOOP("Engine", "The LimeSDR does not run at this sample rate"),
    QT_TRANSLATE_NOOP("Engine", "The LimeSDR cannot be tuned: %1"),
    QT_TRANSLATE_NOOP("Engine", "The LimeSDR cannot be tuned"),
    QT_TRANSLATE_NOOP("Engine", "The LimeSDR is not open"),
    QT_TRANSLATE_NOOP("Engine", "This LimeSDR is already transmitting"),
    QT_TRANSLATE_NOOP("Engine", "This LimeSDR transmits from %1 to %2, not on %3"),
    QT_TRANSLATE_NOOP("Engine", "This LimeSDR receives from %1 to %2, not on %3"),
    QT_TRANSLATE_NOOP("Engine", "The LimeSDR stopped: %1"),
    QT_TRANSLATE_NOOP("Engine", "no samples any more (disconnected?)"),
    QT_TRANSLATE_NOOP("Engine", "no samples taken any more (disconnected?): %1"),
    QT_TRANSLATE_NOOP("Engine", "no samples taken any more (disconnected?)"),
    QT_TRANSLATE_NOOP("Engine", "The radio cannot be opened"),
    QT_TRANSLATE_NOOP("Engine", "The radio cannot be tuned to this frequency"),
    QT_TRANSLATE_NOOP("Engine", "The radio stopped (disconnected or device error)"),
    // reception
    QT_TRANSLATE_NOOP("Engine", "The receive frequency is not valid"),
    QT_TRANSLATE_NOOP("Engine", "Start the reception first"),
    QT_TRANSLATE_NOOP("Engine", "Choose an IQ recording first"),
    QT_TRANSLATE_NOOP("Engine", "Enter the sample rate of the IQ recording"),
    QT_TRANSLATE_NOOP("Engine", "This WAV file is not an IQ recording"),
    QT_TRANSLATE_NOOP("Engine", "End of the IQ recording"),
    QT_TRANSLATE_NOOP("Engine", "This IQ recording is empty"),
    QT_TRANSLATE_NOOP("Engine", "No sound output: the picture is shown without sound"),
    QT_TRANSLATE_NOOP("Engine", "No network socket available"),
    // modulation
    QT_TRANSLATE_NOOP("Engine", "Symbol rate must be between 25 kS/s and 10 MS/s"),
    QT_TRANSLATE_NOOP("Engine", "%1 is not a DVB-S2 MODCOD with short frames"),
    QT_TRANSLATE_NOOP("Engine", "%1 is not a DVB-S2 MODCOD"),
    QT_TRANSLATE_NOOP("Engine", "Invalid DVB-S code rate"),
    QT_TRANSLATE_NOOP("Engine", "Invalid DVB-S2 parameters"),
    QT_TRANSLATE_NOOP("Engine", "Invalid DVB-T parameters"),
    QT_TRANSLATE_NOOP("Engine", "Invalid DVB-T2 parameters"),
    QT_TRANSLATE_NOOP("Engine", "DVB-T supports channels of 100 kHz to 8 MHz"),
    QT_TRANSLATE_NOOP("Engine", "DVB-T2 supports 1.7, 5, 6, 7, 8 and 10 MHz channels"),
    QT_TRANSLATE_NOOP("Engine", "Guard interval %1 is not allowed with this FFT size"),
    QT_TRANSLATE_NOOP("Engine", "Pilot pattern %1 is not allowed with this FFT size and guard interval"),
    QT_TRANSLATE_NOOP("Engine", "Extended carrier mode needs 8K, 16K or 32K"),
    QT_TRANSLATE_NOOP("Engine", "This FFT / pilot pattern combination is not defined"),
    QT_TRANSLATE_NOOP("Engine", "Too few data symbols per T2 frame"),
    QT_TRANSLATE_NOOP("Engine", "T2 frame longer than 250 ms: reduce the number of data symbols (max %1)"),
    QT_TRANSLATE_NOOP("Engine", "T2 frame too short to carry one FEC block"),
    QT_TRANSLATE_NOOP("Engine", "Too many FEC blocks for this frame (max %1)"),
    QT_TRANSLATE_NOOP("Engine", "More TI blocks than FEC blocks"),
    QT_TRANSLATE_NOOP("Engine", "Time interleaver memory exceeded: use at least %1 TI blocks"),
    QT_TRANSLATE_NOOP("Engine", "FM-ATV video deviation must be between 1 and 16 MHz/V"),
    QT_TRANSLATE_NOOP("Engine", "FM-ATV sound subcarrier must be between 5 and 8 MHz"),
    QT_TRANSLATE_NOOP("Engine", "Sample rate above the %1 limit (%2 Msps): disable oversampling"),
    QT_TRANSLATE_NOOP("Engine", "Sample rate below the %1 minimum (%2 Msps): increase the oversampling"),
    // sources and encoding
    QT_TRANSLATE_NOOP("Engine", "Not enough bitrate left for the video (%1 kbit/s): lower the audio bitrate or use a higher symbol rate / code rate"),
    QT_TRANSLATE_NOOP("Engine", "Invalid multiplex bitrate"),
    QT_TRANSLATE_NOOP("Engine", "Cannot open the source"),
    QT_TRANSLATE_NOOP("Engine", "Unsupported source"),
    QT_TRANSLATE_NOOP("Engine", "The source does not deliver data"),
    QT_TRANSLATE_NOOP("Engine", "The TS source cannot be used in the analogue modes: play the file as a video file"),
    QT_TRANSLATE_NOOP("Engine", "Cannot open TS file %1"),
    QT_TRANSLATE_NOOP("Engine", "Cannot open video encoder: %1"),
    QT_TRANSLATE_NOOP("Engine", "Cannot open audio encoder: %1"),
    QT_TRANSLATE_NOOP("Engine", "Video encoder not available in this FFmpeg build"),
    QT_TRANSLATE_NOOP("Engine", "Audio encoder %1 not available"),
    QT_TRANSLATE_NOOP("Engine", "Encoding error"),
    QT_TRANSLATE_NOOP("Engine", "No audio or video stream in %1"),
    QT_TRANSLATE_NOOP("Engine", "Cannot open %1"),
    QT_TRANSLATE_NOOP("Engine", "Cannot write %1"),
    QT_TRANSLATE_NOOP("Engine", "Write error on %1 (disk full?)"),
    QT_TRANSLATE_NOOP("Engine", "Test pattern"),
    QT_TRANSLATE_NOOP("Engine", "End of file"),
    QT_TRANSLATE_NOOP("Engine", "End of TS file"),
    QT_TRANSLATE_NOOP("Engine", "Playing"),
    QT_TRANSLATE_NOOP("Engine", "Playing %1"),
    QT_TRANSLATE_NOOP("Engine", "Replaying %1 (loop %2)"),
    QT_TRANSLATE_NOOP("Engine", "Replaying %1"),
    QT_TRANSLATE_NOOP("Engine", "Opening %1"),
    QT_TRANSLATE_NOOP("Engine", "Connecting to %1"),
    QT_TRANSLATE_NOOP("Engine", "Waiting for %1"),
    QT_TRANSLATE_NOOP("Engine", "Stream interrupted, reconnecting"),
    QT_TRANSLATE_NOOP("Engine", "Camera %1 lost, retrying"),
    QT_TRANSLATE_NOOP("Engine", "Camera %1, only %2 pictures/s: add light, or choose a smaller size or MJPEG"),
    QT_TRANSLATE_NOOP("Engine", "Camera %1, %2 pictures/s"),
    QT_TRANSLATE_NOOP("Engine", "Camera %1: unsupported format"),
    QT_TRANSLATE_NOOP("Engine", "Receiving %1 (no audio)"),
    QT_TRANSLATE_NOOP("Engine", "Receiving %1"),
    QT_TRANSLATE_NOOP("Engine", "Camera %1: %2"),
    QT_TRANSLATE_NOOP("Engine", "Camera permission refused (Android settings > Apps > SDR4ATV)"),
    QT_TRANSLATE_NOOP("Engine", "No camera found"),
    QT_TRANSLATE_NOOP("Engine", "Waiting for the permission"),
    // details of the errors
    QT_TRANSLATE_NOOP("Engine", "access refused"),
    QT_TRANSLATE_NOOP("Engine", "not available on this device"),
    QT_TRANSLATE_NOOP("Engine", "device error"),
    QT_TRANSLATE_NOOP("Engine", "not enough memory in the device"),
    QT_TRANSLATE_NOOP("Engine", "in use by another program"),
    QT_TRANSLATE_NOOP("Engine", "device not found"),
    QT_TRANSLATE_NOOP("Engine", "value not accepted"),
    QT_TRANSLATE_NOOP("Engine", "timeout"),
    QT_TRANSLATE_NOOP("Engine", "Sample buffer: %1"),
    // parameters of a received signal
    QT_TRANSLATE_NOOP("Engine", "normal frames"),
    QT_TRANSLATE_NOOP("Engine", "short frames"),
    QT_TRANSLATE_NOOP("Engine", "pilots"),
    QT_TRANSLATE_NOOP("Engine", "inverted spectrum"),
    QT_TRANSLATE_NOOP("Engine", "roll-off %1"),
    QT_TRANSLATE_NOOP("Engine", "This signal carries data (GSE), not television"),
    QT_TRANSLATE_NOOP("Engine", "guard interval %1"),
    QT_TRANSLATE_NOOP("Engine", "cell ID %1"),
    QT_TRANSLATE_NOOP("Engine", "%1 extended"),
};

struct Pattern {
    const char* english;
    QRegularExpression match;
    int parts;
};

const std::vector<Pattern>& patterns()
{
    static const std::vector<Pattern> list = [] {
        std::vector<Pattern> out;
        for (const char* t : kTexts) {
            QString escaped = QRegularExpression::escape(QString::fromUtf8(t));
            int parts = 0;
            // escape() writes "\%1"
            for (int i = 1; i <= 3; i++) {
                const QString mark = QStringLiteral("\\%%1").arg(i);
                if (escaped.contains(mark)) {
                    escaped.replace(mark, QStringLiteral("(.+?)"));
                    parts++;
                }
            }
            out.push_back({ t, QRegularExpression(QRegularExpression::anchoredPattern(escaped),
                                                  QRegularExpression::DotMatchesEverythingOption),
                            parts });
        }
        return out;
    }();
    return list;
}

} // namespace

QString engineList(const std::string& english)
{
    QStringList parts = QString::fromStdString(english).split(QStringLiteral(", "), Qt::SkipEmptyParts);
    for (QString& p : parts)
        p = engineText(p.toStdString());
    return parts.join(QStringLiteral(", "));
}

QString engineText(const std::string& english)
{
    if (english.empty())
        return {};
    const QString text = QString::fromStdString(english);
    for (const Pattern& p : patterns()) {
        if (p.parts == 0) {
            if (english == p.english)
                return QCoreApplication::translate("Engine", p.english);
            continue;
        }
        const auto m = p.match.match(text);
        if (!m.hasMatch())
            continue;
        QString out = QCoreApplication::translate("Engine", p.english);
        for (int i = p.parts; i >= 1; i--)
            out.replace(QStringLiteral("%%1").arg(i), engineText(m.captured(i).toStdString()));
        return out;
    }
    return text;
}

} // namespace sdr4atv
