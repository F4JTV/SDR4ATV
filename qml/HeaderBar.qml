import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

// Desktop header: both directions side by side, whatever the tab.
Rectangle {
    id: bar

    readonly property string standardText: App.analog ? (App.settings.anaSystem === 2 ? "FM-ATV" : "AM-ATV")
                                                      : (["DVB-T", "DVB-T2", "DVB-S", "DVB-S2"][App.settings.standard] ?? "")

    component Divider: Rectangle {
        Layout.preferredWidth: 1
        Layout.fillHeight: true
        Layout.topMargin: 12
        Layout.bottomMargin: 12
        color: Theme.panelBorder
    }

    implicitHeight: 64
    color: Theme.panel
    border.color: Theme.panelBorder

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 18
        anchors.rightMargin: 18
        spacing: 18

        ColumnLayout {
            spacing: 0
            Label {
                text: "SDR4ATV"
                font.pixelSize: 20
                font.bold: true
                font.letterSpacing: 1
            }
            Label {
                text: qsTr("Amateur television")
                color: Theme.textFaint
                font.pixelSize: 11
            }
        }

        Divider {}

        HeaderSide {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            caption: qsTr("RECEIVE")
            detail: Rx.receiving ? [Rx.stats.standard, Rx.stats.modulation].join(" ") : ""
            frequencyHz: Rx.frequencyHz
            on: Rx.receiving
            running: Rx.running
            lit: Theme.good
            stateText: Rx.running ? (Rx.stats.state ?? "") : qsTr("OFF", "receiver or transmitter")
            startText: qsTr("Receive", "button")
            stopText: qsTr("Stop")
            startColor: "#174766"
            onStart: Rx.start()
            onStop: Rx.stop()
        }

        Divider {}

        HeaderSide {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            caption: qsTr("TRANSMIT")
            detail: bar.standardText
            frequencyHz: App.frequencyHz
            on: App.onAir
            blinking: true
            running: App.running
            lit: Theme.onAir
            stateText: App.onAir ? qsTr("ON AIR") : App.running ? (App.stats.state ?? "") : qsTr("OFF", "receiver or transmitter")
            startText: qsTr("Transmit", "button")
            stopText: qsTr("Stop")
            onStart: App.start()
            onStop: App.stop()
        }
    }
}
