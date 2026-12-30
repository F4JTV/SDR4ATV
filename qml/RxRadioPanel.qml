import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

// The radio that receives.
Card {
    id: panel

    readonly property int radio: App.settings.rxRadio
    readonly property bool file: radio === 4
    // HackRF, RTL-SDR, Airspy, bladeRF, the ANT input of the HydraSDR, and the inputs A and B of the SDRplay
    readonly property bool antennaPower: [0, 3, 5, 9].includes(radio) || (radio === 6 && App.settings.rxHydraInput === 0) || (radio === 7 && App.settings.rxSdrplayInput < 2)
    // Windows: the radios that work with WinUSB
    readonly property bool driverTool: App.canInstallDrivers && [0, 3, 5, 6, 8].includes(radio)
    // the API of SDRplay and the library of the bladeRF do not exist for Android
    readonly property bool android: Qt.platform.os === "android"

    title: qsTr("Receiver (RX)")

    Component {
        id: hackrf
        DeviceCombo {
            key: "rxHackrfSerial"
            devices: App.hackrfDevices
        }
    }
    Component {
        id: rtl
        DeviceCombo {
            key: "rxRtlSerial"
            devices: Rx.rtlDevices
        }
    }
    Component {
        id: airspy
        DeviceCombo {
            key: "rxAirspySerial"
            devices: Rx.airspyDevices
        }
    }
    Component {
        id: hydra
        DeviceCombo {
            key: "rxHydraSerial"
            devices: Rx.hydraDevices
        }
    }
    Component {
        id: sdrplay
        ColumnLayout {
            DeviceCombo {
                key: "rxSdrplaySerial"
                devices: Rx.sdrplayDevices
            }
            Note {
                color: Theme.warning
                text: Rx.sdrplayError
            }
            Button {
                visible: Rx.sdrplayError.length > 0
                text: qsTr("Open sdrplay.com")
                onClicked: Qt.openUrlExternally("https://sdrplay.com/hardware-api/")
            }
        }
    }
    Component {
        id: fobos
        DeviceCombo {
            key: "rxFobosSerial"
            devices: Rx.fobosDevices
        }
    }
    Component {
        id: bladerf
        BladeRfDevices {
            key: "rxBladerfSerial"
        }
    }
    Component {
        id: lime
        ColumnLayout {
            DeviceCombo {
                key: "rxLimeSerial"
                devices: App.limeDevices
            }
            Note {
                color: Theme.warning
                text: App.limeError
            }
        }
    }
    Component {
        id: pluto
        PlutoDevice {
            deviceKey: "rxPlutoDevice"
            addressKey: "rxPlutoAddress"
            busy: Rx.running
        }
    }
    Component {
        id: recording
        FilePicker {
            key: "rxIqPath"
            dialogTitle: qsTr("Choose an IQ recording")
            nameFilters: [qsTr("IQ recordings (*.cs8 *.iq *.cu8 *.cs16 *.cf32 *.wav)"), qsTr("All files (*)")]
        }
    }

    FormGrid {
        enabled: !Rx.running

        FormLabel {
            text: qsTr("Radio")
        }
        SettingCombo {
            key: "rxRadio"
            model: ["RTL-SDR", "Airspy R2 / Mini", "HydraSDR RFOne", "Fobos SDR"].concat(panel.android ? [] : ["SDRplay RSP", "bladeRF"], ["HackRF", "ADALM-Pluto / Pluto+", "LimeSDR", qsTr("IQ recording")])
            values: [3, 5, 6, 8].concat(panel.android ? [] : [7, 9], [0, 1, 2, 4])
        }

        FormLabel {
            text: panel.file ? qsTr("File") : qsTr("Device")
        }
        Loader {
            Layout.fillWidth: true
            sourceComponent: panel.radio === 0 ? hackrf : panel.radio === 1 ? pluto : panel.radio === 2 ? lime : panel.radio === 3 ? rtl
                             : panel.radio === 5 ? airspy : panel.radio === 6 ? hydra : panel.radio === 7 ? sdrplay
                             : panel.radio === 8 ? fobos : panel.radio === 9 ? bladerf : recording
        }

        FormLabel {
            visible: panel.driverTool
            text: qsTr("USB driver")
        }
        Button {
            visible: panel.driverTool
            text: qsTr("Install it")
            onClicked: App.installDrivers()
        }

        FormLabel {
            visible: panel.radio === 2
            text: qsTr("Antenna input")
        }
        SettingCombo {
            visible: panel.radio === 2
            key: "rxLimeAntenna"
            model: [qsTr("Automatic"), "LNAH", "LNAL", "LNAW"]
            values: [255, 1, 2, 3]
        }
        FormLabel {
            visible: panel.radio === 6
            text: qsTr("Antenna input")
        }
        SettingCombo {
            visible: panel.radio === 6
            key: "rxHydraInput"
            model: ["ANT", "CABLE1", "CABLE2"]
            values: [0, 1, 2]
        }
        FormLabel {
            visible: panel.radio === 7
            text: qsTr("Antenna input")
        }
        SettingCombo {
            visible: panel.radio === 7
            key: "rxSdrplayInput"
            model: [qsTr("A, tuner 1, or the only one"), qsTr("B, or tuner 2"), qsTr("C (RSPdx)")]
            values: [0, 1, 2]
        }
        FormLabel {
            visible: panel.radio === 7
            text: qsTr("Filters")
        }
        SettingSwitch {
            visible: panel.radio === 7
            key: "rxSdrplayFilters"
            text: qsTr("Against FM and DAB broadcasters")
        }

        FormLabel {
            visible: panel.file
            text: qsTr("Sample rate (MHz)")
        }
        SettingNumber {
            visible: panel.file
            key: "rxIqRateMHz"
            decimals: 6
            minimum: 0.05
            maximum: 61.44
        }
        FormLabel {
            visible: panel.file
            text: qsTr("Loop")
        }
        SettingSwitch {
            visible: panel.file
            key: "rxIqLoop"
        }
        Note {
            visible: panel.file
            text: qsTr(".cs8 .iq (HackRF), .cu8 (rtl_sdr), .cs16, .cf32, or .wav (SDR++, SDR4ATV), which contains its sample rate. The signal is expected at the receive frequency, or at the one in the name of the file.")
        }

        FormLabel {
            visible: !panel.file
            text: qsTr("Oscillator error")
        }
        RowLayout {
            visible: !panel.file
            Layout.fillWidth: true
            SettingNumber {
                key: "rxPpm"
                decimals: 1
                minimum: -200
                maximum: 200
            }
            Label {
                text: qsTr("ppm")
                color: Theme.textDim
            }
        }

        FormLabel {
            visible: panel.antennaPower
            text: qsTr("Antenna power")
        }
        SettingSwitch {
            visible: panel.antennaPower
            key: "rxBiasTee"
            text: panel.radio === 0 ? qsTr("3.3 V on the connector (preamplifier)") : panel.radio === 7 ? qsTr("4.7 V on the connector (preamplifier)")
                  : panel.radio === 9 ? qsTr("On the connector (2.0 micro only)") : qsTr("4.5 V on the connector (preamplifier)")
        }
        Note {
            visible: panel.antennaPower && App.settings.rxBiasTee
            color: Theme.warning
            text: qsTr("Never with an antenna that is a short circuit for direct current, nor with a transmitter on the cable.")
        }
    }
    RowLayout {
        Layout.fillWidth: true
        // the middle of an FM-ATV signal is not exact enough
        visible: Rx.receiving && !panel.file && !(App.settings.rxMode === 4 && App.settings.rxAnaSystem === 2)
        spacing: 10
        Button {
            text: qsTr("Correct the oscillator")
            onClicked: Rx.calibrate()
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: Theme.textFaint
            font.pixelSize: Theme.smallSize
            text: App.settings.rxLoMHz > 0
                  ? qsTr("The signal is %1 kHz off. Behind a converter, correct its LO instead.").arg((Math.round((Rx.stats.offsetHz ?? 0) / 100) / 10 + 0).toFixed(1))
                  : qsTr("The signal is %1 kHz off: use this only if its frequency is exact.").arg((Math.round((Rx.stats.offsetHz ?? 0) / 100) / 10 + 0).toFixed(1))
        }
    }
    Label {
        Layout.fillWidth: true
        visible: text.length > 0
        wrapMode: Text.Wrap
        color: Theme.textFaint
        font.pixelSize: Theme.smallSize
        text: [qsTr("Up to 6 GHz, spans of 2 to 20 MHz. It cannot receive while it transmits: to do both, choose another radio for one of them."),
               qsTr("325 to 3800 MHz as delivered. It can receive and transmit at the same time; both then share the sample rate and the link."),
               qsTr("30 MHz to 3.8 GHz. It can receive and transmit at the same time; both then share the sample rate."),
               qsTr("24 to 1766 MHz, 2.4 MHz of span: symbol rates up to about 1.4 MS/s. Enough for narrow DATV and for QO-100 behind an LNB."),
               "",
               qsTr("24 to 1750 MHz, 12 bits. Spans of 2.5 and 10 MHz (R2) or 3 and 6 MHz (Mini): the nearest one is used."),
               qsTr("24 to 1800 MHz, 12 bits, spans of 2.5, 5 and 10 MHz."),
               qsTr("RSP1, RSP1A, RSP1B, RSP2, RSPduo, RSPdx, RSPdx-R2: up to 2 GHz, 14 bits, spans of 2 to 10 MHz. The RSP1A and RSP1B can feed a preamplifier, the others only on input B; the RSP1 cannot."),
               qsTr("50 MHz to 6 GHz, 14 bits, spans of 8 to 25 MHz. It needs a USB 3 port and a fast computer."),
               qsTr("bladeRF 2.0 micro: 70 MHz to 6 GHz. bladeRF x40 and x115: 300 MHz to 3.8 GHz. 12 bits, spans of 2.5 to 20 MHz, on RX or RX1. It can receive and transmit at the same time.")][panel.radio] ?? ""
    }
    Label {
        Layout.fillWidth: true
        visible: Rx.sharedRadio
        wrapMode: Text.Wrap
        color: Theme.accent
        font.pixelSize: Theme.smallSize
        text: qsTr("The transmitter uses the same radio: the reception stops for a moment when the transmission starts, and goes on at its sample rate.")
    }
    Label {
        Layout.fillWidth: true
        visible: Rx.running
        color: Theme.textFaint
        font.pixelSize: Theme.smallSize
        text: qsTr("Stop the reception to change the radio.")
    }
}
