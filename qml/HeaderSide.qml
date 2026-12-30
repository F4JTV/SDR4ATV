import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// One direction in the header: what, where, its state, and its button.
RowLayout {
    id: side

    property string caption
    property string detail
    property real frequencyHz: 0
    property color lit: Theme.good
    property bool on: false       // receiving, or on air
    property bool running: false
    property bool blinking: false
    property string stateText
    property string startText
    property string stopText
    property color startColor: "#164a35"

    signal start
    signal stop

    spacing: 14

    ColumnLayout {
        Layout.fillWidth: true
        spacing: 0
        Label {
            Layout.fillWidth: true
            elide: Text.ElideRight
            text: side.detail.length > 0 ? qsTr("%1  ·  %2").arg(side.caption).arg(side.detail) : side.caption
            color: Theme.textDim
            font.pixelSize: 11
        }
        Label {
            text: qsTr("%1 MHz").arg(Number(side.frequencyHz / 1e6).toFixed(3))
            font.family: Theme.monoFamily
            font.pixelSize: 22
            color: side.on ? side.lit : Theme.text
        }
    }

    Rectangle {
        implicitWidth: Math.max(108, pillRow.implicitWidth + 24)
        implicitHeight: 28
        radius: 14
        color: side.on ? Qt.darker(side.lit, 4.5) : Theme.field
        border.color: side.on ? side.lit : Theme.panelBorder

        RowLayout {
            id: pillRow
            anchors.centerIn: parent
            spacing: 8
            Rectangle {
                implicitWidth: 10
                implicitHeight: 10
                radius: 5
                color: side.on ? side.lit : side.running ? Theme.warning : Theme.textFaint
                SequentialAnimation on opacity {
                    running: side.on && side.blinking
                    loops: Animation.Infinite
                    alwaysRunToEnd: true
                    OpacityAnimator {
                        to: 0.25
                        duration: 600
                    }
                    OpacityAnimator {
                        to: 1.0
                        duration: 600
                    }
                }
            }
            Label {
                text: side.stateText
                font.bold: true
                font.pixelSize: 12
                color: side.on ? side.lit : Theme.textDim
            }
        }
    }

    Button {
        Layout.preferredWidth: 132
        Layout.preferredHeight: 40
        text: side.running ? side.stopText : side.startText
        font.bold: true
        onClicked: side.running ? side.stop() : side.start()
        palette.button: side.running ? "#5a1a1c" : side.startColor
        palette.buttonText: "#ffffff"
    }
}
