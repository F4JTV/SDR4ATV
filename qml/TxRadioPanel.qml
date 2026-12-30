import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

// The radio that transmits.
Card {
    id: panel

    readonly property int radio: App.settings.outputMode
    readonly property bool file: radio === 1
    // the library of the bladeRF does not exist for Android
    readonly property bool android: Qt.platform.os === "android"

    title: qsTr("Transmitter (TX)")

    Component {
        id: hackrf
        DeviceCombo {
            key: "hackrfSerial"
            devices: App.hackrfDevices
        }
    }
    Component {
        id: lime
        ColumnLayout {
            DeviceCombo {
                key: "limeSerial"
                devices: App.limeDevices
            }
            Note {
                color: Theme.warning
                text: App.limeError
            }
        }
    }
    Component {
        id: bladerf
        BladeRfDevices {
            key: "bladerfSerial"
        }
    }
    Component {
        id: pluto
        PlutoDevice {
            deviceKey: "plutoDevice"
            addressKey: "plutoAddress"
            transmitter: true
            busy: App.running
        }
    }
    Component {
        id: iqFile
        FilePicker {
            key: "iqFilePath"
            saveMode: true
            dialogTitle: qsTr("Record IQ to")
            nameFilters: [qsTr("Signed 8-bit IQ (*.cs8 *.iq)"), qsTr("All files (*)")]
        }
    }

    FormGrid {
        enabled: !App.running

        FormLabel {
            text: qsTr("Radio")
        }
        SettingCombo {
            key: "outputMode"
            model: ["HackRF", "ADALM-Pluto / Pluto+", "LimeSDR"].concat(panel.android ? [] : ["bladeRF"], [qsTr("IQ file (8-bit, for hackrf_transfer)")])
            values: [0, 2, 3].concat(panel.android ? [] : [4], [1])
        }

        FormLabel {
            text: panel.file ? qsTr("File") : qsTr("Device")
        }
        Loader {
            Layout.fillWidth: true
            sourceComponent: panel.radio === 0 ? hackrf : panel.radio === 1 ? iqFile : panel.radio === 2 ? pluto
                             : panel.radio === 4 ? bladerf : lime
        }
        Note {
            visible: panel.file
            text: qsTr("About %1 MB per minute at %2 Msps")
                  .arg(Math.round((App.modInfo.sampleRate || 0) * 2 * 60 / 1e6))
                  .arg(Number((App.modInfo.sampleRate || 0) / 1e6).toFixed(6))
        }

        FormLabel {
            text: qsTr("Transverter LO (MHz)")
        }
        RowLayout {
            Layout.fillWidth: true
            SettingNumber {
                key: "txLoMHz"
                decimals: 3
                maximum: 50000
            }
            Label {
                color: Theme.textFaint
                text: App.settings.txLoMHz > 0 ? "" : qsTr("0 = none")
            }
        }
        Note {
            visible: App.settings.txLoMHz > 0
            text: qsTr("The transverter adds this frequency: the radio transmits on %1 MHz.").arg(Number(App.radioFrequencyHz / 1e6).toFixed(3))
        }

        FormLabel {
            text: qsTr("Fine offset (kHz)")
        }
        SettingNumber {
            key: "fineOffsetKHz"
            decimals: 1
            minimum: -2000
            maximum: 2000
        }
    }
    Label {
        Layout.fillWidth: true
        visible: text.length > 0
        wrapMode: Text.Wrap
        color: Theme.textFaint
        font.pixelSize: Theme.smallSize
        text: [qsTr("Up to 6 GHz, about 0 to +15 dBm depending on the frequency."), "",
               qsTr("325 to 3800 MHz as delivered, up to about +7 dBm."),
               qsTr("30 MHz to 3.8 GHz, up to about +10 dBm. It calibrates itself at each start: put the amplifier on after that."),
               qsTr("bladeRF 2.0 micro: 47 MHz to 6 GHz. bladeRF x40 and x115: 300 MHz to 3.8 GHz. On TX or TX1, about 0 dBm at a gain of 60 dB.")][panel.radio] ?? ""
    }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        color: Theme.warning
        font.pixelSize: Theme.smallSize
        text: qsTr("The output of an SDR also contains harmonics and images: before an amplifier or an antenna, use a band-pass filter.")
    }
    Label {
        Layout.fillWidth: true
        visible: App.running
        color: Theme.textFaint
        font.pixelSize: Theme.smallSize
        text: qsTr("Stop the transmission to change the radio.")
    }
}
