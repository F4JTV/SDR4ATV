import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

// The transport stream: programme, recording, and sending it to other programs.
Card {
    id: panel

    readonly property var s: Rx.stats
    readonly property bool analogue: App.settings.rxMode === 4

    function megabytes(n) {
        return qsTr("%1 MB").arg(((n ?? 0) / 1e6).toFixed(1));
    }

    title: analogue ? qsTr("Recording and network") : qsTr("Transport stream")

    FormGrid {
        FormLabel {
            visible: Rx.programs.length > 1
            text: qsTr("Programme")
        }
        ComboBox {
            visible: Rx.programs.length > 1
            Layout.fillWidth: true
            model: Rx.programs.map(p => p.name)
            currentIndex: Rx.programs.findIndex(p => p.id === panel.s.programId)
            onActivated: index => Rx.selectProgram(Rx.programs[index].id)
        }

        FormLabel {
            text: qsTr("Record")
        }
        KeyRow {
            Button {
                Layout.fillWidth: App.mobile
                enabled: Rx.running
                text: Rx.recording ? qsTr("Stop (%1)").arg(panel.megabytes(panel.s.recordedBytes)) : qsTr("Programme (.ts)")
                palette.button: Rx.recording ? "#5a1a1c" : "#262b33"
                onClicked: Rx.toggleRecording()
            }
            Button {
                Layout.fillWidth: App.mobile
                enabled: Rx.running
                text: Rx.recordingIq ? qsTr("Stop (%1)").arg(panel.megabytes(panel.s.iqBytes)) : qsTr("IQ samples (.wav)")
                palette.button: Rx.recordingIq ? "#5a1a1c" : "#262b33"
                onClicked: Rx.toggleIqRecording()
            }
        }

        FormLabel {
            text: qsTr("Send to VLC (UDP)")
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            SettingSwitch {
                key: "rxUdp"
                Layout.fillWidth: false
                text: ""
            }
            SettingText {
                key: "rxUdpAddress"
                placeholderText: "127.0.0.1:1234"
            }
        }
        Note {
            visible: App.settings.rxUdp
            text: qsTr("In VLC on this computer, open udp://@:1234.")
        }
        Note {
            visible: panel.analogue
            text: qsTr("For the .ts file and for VLC, the picture is encoded in H.264 while it is received.")
        }
    }

    ValueRow {
        visible: !panel.analogue
        name: qsTr("Packets lost")
        value: Rx.receiving ? String(panel.s.tsErrors ?? 0) : "—"
        valueColor: (panel.s.tsErrors ?? 0) > 0 ? Theme.warning : Theme.text
    }
    ValueRow {
        visible: !panel.analogue
        name: qsTr("Damaged pictures")
        value: Rx.receiving ? qsTr("%1 of %2").arg(panel.s.videoErrors ?? 0).arg(panel.s.pictures ?? 0) : "—"
        valueColor: (panel.s.videoErrors ?? 0) > 0 ? Theme.warning : Theme.text
    }
    ValueRow {
        name: qsTr("Sound gaps")
        value: Rx.receiving ? String(panel.s.soundGaps ?? 0) : "—"
    }
}
