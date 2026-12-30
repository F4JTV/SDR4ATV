import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

// Compact header of the phone layout: the direction of the current tab (the
// receiver on the settings page), its frequency, its state and its button. It
// is drawn under the camera cutout and the system bars (ApplicationWindow only
// protects its content, not its header), and keeps its own content out of that
// area.
Rectangle {
    id: bar

    readonly property bool tx: App.settings.tab === 1
    readonly property bool on: tx ? App.onAir : Rx.receiving
    readonly property bool running: tx ? App.running : Rx.running
    readonly property color lit: tx ? Theme.onAir : Theme.good
    readonly property string stateText: tx ? (App.onAir ? qsTr("ON AIR") : App.running ? (App.stats.state ?? "") : qsTr("OFF", "receiver or transmitter"))
                                           : (Rx.running ? (Rx.stats.state ?? "") : qsTr("OFF", "receiver or transmitter"))

    implicitHeight: row.implicitHeight + 20 + App.safeTop
    color: Theme.panel

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: bar.on ? 3 : 1
        color: bar.on ? bar.lit : Theme.panelBorder
    }

    RowLayout {
        id: row
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.topMargin: App.safeTop + 10
        anchors.leftMargin: App.safeLeft + 16
        anchors.rightMargin: App.safeRight + 12
        spacing: 12

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Rectangle {
                    implicitWidth: 10
                    implicitHeight: 10
                    radius: 5
                    color: bar.on ? bar.lit : bar.running ? Theme.warning : Theme.textFaint
                }
                Label {
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    fontSizeMode: Text.HorizontalFit
                    minimumPixelSize: 10
                    text: qsTr("%1  ·  %2").arg(bar.tx ? qsTr("TRANSMIT") : qsTr("RECEIVE")).arg(bar.stateText)
                    font.pixelSize: 13
                    font.bold: true
                    color: bar.on ? bar.lit : Theme.textDim
                }
            }
            Label {
                Layout.fillWidth: true
                text: qsTr("%1 MHz").arg(Number((bar.tx ? App.frequencyHz : Rx.frequencyHz) / 1e6).toFixed(3))
                font.family: Theme.monoFamily
                font.pixelSize: 24
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: 14
                color: bar.on ? bar.lit : Theme.text
            }
        }

        Button {
            Layout.preferredWidth: Math.min(150, bar.width * 0.38)
            Layout.preferredHeight: 60
            text: bar.running ? qsTr("Stop") : bar.tx ? qsTr("Transmit", "button") : qsTr("Receive", "button")
            font.bold: true
            font.pixelSize: 18
            onClicked: {
                if (bar.tx)
                    bar.running ? App.stop() : App.start();
                else
                    bar.running ? Rx.stop() : Rx.start();
            }
            palette.button: bar.running ? "#8a2226" : bar.tx ? "#1a6a49" : "#1f5c84"
            palette.buttonText: "#ffffff"
        }
    }
}
