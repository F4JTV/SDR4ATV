import QtQuick
import QtQuick.Controls
import SDR4ATV.Backend

// The received picture alone on the screen of a computer (Escape or a double
// click to leave).
DarkWindow {
    id: window

    visible: true
    visibility: Window.FullScreen
    color: "black"
    title: qsTr("SDR4ATV — reception")

    Shortcut {
        sequence: "Escape"
        enabled: !Rx.teletext.open
        onActivated: window.close()
    }
    Shortcut {
        sequence: "T"
        enabled: Rx.teletext.available || Rx.teletext.open
        onActivated: Rx.teletext.open = !Rx.teletext.open
    }
    VideoScreen {
        anchors.fill: parent
        onLeave: window.close()
    }
}
