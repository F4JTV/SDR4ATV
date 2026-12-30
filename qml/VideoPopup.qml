import QtQuick
import QtQuick.Controls
import SDR4ATV.Backend

// The received picture alone on the screen of a phone, which has a single
// window (Back or a double tap to leave).
Popup {
    id: popup

    parent: Overlay.overlay
    x: 0
    y: 0
    width: parent ? parent.width : 0
    height: parent ? parent.height : 0
    padding: 0
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape
    visible: true

    Component.onCompleted: App.landscape(true)
    Component.onDestruction: App.landscape(false)

    background: null
    contentItem: VideoScreen {
        focus: true
        Keys.onBackPressed: event => {
            event.accepted = true;
            popup.close();
        }
        onLeave: popup.close()
    }
}
