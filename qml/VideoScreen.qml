import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

// The received picture alone, with its teletext. The keys come with a movement
// of the mouse, or a touch.
Rectangle {
    id: screen

    property point pointer: Qt.point(-10, -10)
    // on a phone lying on its side, the teletext keys go beside the page
    readonly property bool aside: App.mobile && Rx.teletext.open && width > height

    signal leave

    color: "black"

    HoverHandler {
        enabled: !App.mobile
        cursorShape: keys.visible || Rx.teletext.open ? Qt.ArrowCursor : Qt.BlankCursor
        onPointChanged: { // also comes when only the picture has changed
            const at = point.scenePosition;
            if (hovered && (Math.abs(at.x - screen.pointer.x) > 2 || Math.abs(at.y - screen.pointer.y) > 2)) {
                screen.pointer = Qt.point(at.x, at.y);
                hide.restart();
            }
        }
    }
    Timer {
        id: hide
        interval: 4000
        running: true
    }

    VideoView {
        anchors.fill: parent
        controller: Rx
        TapHandler {
            onTapped: hide.restart()
            onDoubleTapped: screen.leave()
        }
    }
    TeletextOverlay {
        anchors.fill: parent
        anchors.bottomMargin: keys.visible && !screen.aside ? keys.height : 0
        anchors.rightMargin: keys.visible && screen.aside ? keys.width : 0
    }
    Label {
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.margins: 24
        visible: !Rx.receiving
        font.pixelSize: 22
        color: Theme.warning
        text: Rx.stats.state ?? ""
    }
    Rectangle {
        id: keys
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        width: screen.aside ? Math.min(360, parent.width * 0.48) : parent.width
        height: screen.aside ? parent.height : line.implicitHeight + 20
        color: screen.aside ? "#1a1e24" : "#d01a1e24"
        visible: hide.running || (App.mobile && Rx.teletext.open)

        GridLayout {
            id: line
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.margins: 10
            columns: keys.width > 700 ? 2 : 1
            columnSpacing: 20

            TeletextBar {
                Layout.fillWidth: true
                visible: Rx.teletext.open
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight | Qt.AlignBottom
                Layout.fillWidth: line.columns === 1
                spacing: 10
                Button {
                    Layout.fillWidth: App.mobile
                    focusPolicy: Qt.NoFocus
                    enabled: Rx.teletext.available || Rx.teletext.open
                    checkable: true
                    checked: Rx.teletext.open
                    palette.button: checked ? "#2b5a70" : "#262b33"
                    text: qsTr("Teletext")
                    onToggled: Rx.teletext.open = checked
                }
                Button {
                    Layout.fillWidth: App.mobile
                    focusPolicy: Qt.NoFocus
                    text: qsTr("Leave full screen")
                    onClicked: screen.leave()
                }
            }
        }
    }
}
