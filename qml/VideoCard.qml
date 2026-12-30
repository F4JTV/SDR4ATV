import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

// The received picture, who sends it, and the sound.
Rectangle {
    id: card

    readonly property var s: Rx.stats
    readonly property real controlsHeight: controls.implicitHeight + 22
                                           + (teletextBar.visible ? teletextBar.implicitHeight + 10 : 0)
    readonly property bool lost: Rx.running && video.hasPicture && !Rx.receiving

    Layout.fillWidth: true
    implicitHeight: 300
    color: Theme.panel
    border.color: Theme.panelBorder
    radius: Theme.radius

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 1
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: "#06080a"

            VideoView {
                id: video
                anchors.fill: parent
                controller: fullScreen.active ? null : Rx
                TapHandler {
                    onDoubleTapped: fullScreen.active = Rx.running
                }
            }
            ColumnLayout {
                anchors.centerIn: parent
                width: parent.width - 60
                visible: !video.hasPicture
                spacing: 6
                Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    text: fullScreen.active ? qsTr("Shown in full screen")
                          : !Rx.running ? qsTr("The receiver is off")
                          : Rx.receiving ? qsTr("Waiting for the first complete picture…") : (card.s.state ?? "")
                    color: Theme.textDim
                    font.pixelSize: 18
                }
                Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    color: Theme.textFaint
                    text: Rx.running && !Rx.receiving ? qsTr("Click a signal in the spectrum to receive it.") : ""
                }
            }
            TeletextOverlay {
                anchors.fill: parent
                enabled: !fullScreen.active
                opacity: enabled ? 1 : 0
            }
            Rectangle {
                visible: card.lost
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.margins: 12
                width: lostText.implicitWidth + 20
                height: 28
                radius: 14
                color: "#c03a1416"
                border.color: Theme.onAir
                Label {
                    id: lostText
                    anchors.centerIn: parent
                    text: qsTr("Signal lost")
                    font.bold: true
                    color: "#ffd7d4"
                }
            }
        }

        TeletextBar {
            id: teletextBar
            visible: Rx.teletext.open
            Layout.fillWidth: true
            Layout.margins: 10
            Layout.bottomMargin: 0
            Layout.leftMargin: 14
        }
        GridLayout {
            id: controls
            Layout.fillWidth: true
            Layout.margins: 10
            Layout.leftMargin: 14
            columns: App.mobile ? 1 : 3
            columnSpacing: 12
            rowSpacing: 10

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                Label {
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    font.pixelSize: 18
                    font.bold: true
                    text: card.s.service ? card.s.service : "—"
                }
                Label {
                    Layout.fillWidth: true
                    elide: App.mobile ? Text.ElideNone : Text.ElideRight
                    wrapMode: App.mobile ? Text.Wrap : Text.NoWrap
                    color: Theme.textDim
                    font.pixelSize: Theme.smallSize
                    text: [card.s.provider, card.s.video, card.s.audio, Rx.teletext.available ? qsTr("Teletext") : ""].filter(t => t).join("  ·  ")
                }
            }
            RowLayout {
                Layout.fillWidth: App.mobile
                spacing: 12
                Button {
                    id: mute
                    checkable: true
                    checked: App.settings.rxMuted
                    text: checked ? qsTr("Sound off") : qsTr("Sound on")
                    onToggled: App.settings.rxMuted = checked
                }
                ColumnLayout {
                    Layout.preferredWidth: 130
                    spacing: 2
                    Slider {
                        Layout.fillWidth: true
                        enabled: !mute.checked
                        value: App.settings.rxVolume
                        onMoved: App.settings.rxVolume = value
                    }
                    Rectangle { // sound level
                        Layout.fillWidth: true
                        implicitHeight: 3
                        radius: 1
                        color: Theme.field
                        Rectangle {
                            width: parent.width * Math.min(1, card.s.soundLevel ?? 0)
                            height: parent.height
                            radius: 1
                            color: Theme.good
                        }
                    }
                }
            }
            KeyRow {
                Layout.fillWidth: App.mobile
                columnSpacing: 12
                Button {
                    Layout.fillWidth: true
                    enabled: video.hasPicture || fullScreen.active
                    text: qsTr("Snapshot")
                    onClicked: Rx.snapshot()
                }
                Button {
                    Layout.fillWidth: true
                    enabled: Rx.teletext.available || Rx.teletext.open
                    checkable: true
                    checked: Rx.teletext.open
                    palette.button: checked ? "#2b5a70" : "#262b33"
                    text: qsTr("Teletext")
                    onToggled: Rx.teletext.open = checked
                }
                Button {
                    Layout.fillWidth: true
                    enabled: Rx.running
                    text: qsTr("Full screen")
                    onClicked: fullScreen.active = true
                }
            }
        }
    }

    Loader {
        id: fullScreen
        active: false
        sourceComponent: App.mobile ? phoneScreen : computerScreen
    }
    Component {
        id: computerScreen
        VideoWindow {
            onClosing: fullScreen.active = false
        }
    }
    Component {
        id: phoneScreen
        VideoPopup {
            onClosed: fullScreen.active = false
        }
    }
}
