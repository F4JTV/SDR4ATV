import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

// Version, licence and the notices that the licences ask for.
Card {
    title: qsTr("About")

    Label {
        text: qsTr("SDR4ATV %1").arg(App.version)
        font.bold: true
        font.pixelSize: 16
    }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        color: Theme.textDim
        text: qsTr("Amateur television, analogue and digital. Free software under the GNU GPL, version 3 or later, without any warranty.")
    }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        color: Theme.textDim
        font.pixelSize: Theme.smallSize
        textFormat: Text.StyledText
        linkColor: Theme.accent
        onLinkActivated: link => Qt.openUrlExternally(link)
        // The first two lines are asked for, word for word, by the licence of
        // OnAir (src/third_party/onair/ADDITIONAL-TERMS.md): not translated.
        text: "Based on OnAir by Kristijonas Adomaitis - <a href=\"https://on-air.dev\">https://on-air.dev</a><br>"
              + "OnAir contributors: <a href=\"https://github.com/adswill/OnAir-SDR/blob/main/CONTRIBUTORS.md\">https://github.com/adswill/OnAir-SDR/blob/main/CONTRIBUTORS.md</a>"
    }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        color: Theme.textFaint
        font.pixelSize: Theme.smallSize
        text: qsTr("Also contains or uses: the DVB modulators of GNU Radio (gr-dtv, Ron Economos), hacktv (Philip Heron), FFmpeg, x264, x265, FFTW, Qt, libhackrf, librtlsdr (RTL-SDR Blog), libairspy, libhydrasdr, libfobos (RigExpert), libwdi, LimeSuite, miniaudio.")
    }
}
