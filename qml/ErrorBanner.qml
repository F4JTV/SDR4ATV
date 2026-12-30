import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

// Errors of the receiver and of the transmitter.
ColumnLayout {
    id: banners

    Layout.fillWidth: true
    visible: Rx.lastError.length > 0 || App.lastError.length > 0
    spacing: 6

    component Banner: Rectangle {
        id: banner

        property string message

        signal dismissed

        Layout.fillWidth: true
        implicitHeight: row.implicitHeight + 16
        visible: message.length > 0
        color: "#3a1416"
        border.color: Theme.onAir
        radius: Theme.radius

        RowLayout {
            id: row
            anchors.fill: parent
            anchors.margins: 8
            anchors.leftMargin: 14
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: banner.message
                color: "#ffd7d4"
            }
            Button {
                text: qsTr("Dismiss")
                onClicked: banner.dismissed()
            }
        }
    }

    Banner {
        message: Rx.lastError.length > 0 ? qsTr("Reception: %1").arg(Rx.lastError) : ""
        onDismissed: Rx.clearError()
    }
    Banner {
        message: App.lastError.length > 0 ? qsTr("Transmission: %1").arg(App.lastError) : ""
        onDismissed: App.clearError()
    }
}
