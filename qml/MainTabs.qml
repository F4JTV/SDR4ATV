import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

// Receive, transmit, settings.
TabBar {
    id: tabs

    Component.onCompleted: currentIndex = App.settings.tab
    onCurrentIndexChanged: App.settings.tab = currentIndex

    component Entry: TabButton {
        property bool lit: false
        property color lamp: Theme.good
        implicitHeight: App.mobile ? 58 : 36
        font.pixelSize: App.mobile ? 15 : 14
        font.bold: true

        Rectangle {
            visible: parent.lit
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 8
            width: 8
            height: 8
            radius: 4
            color: parent.lamp
        }
    }

    Entry {
        text: qsTr("Receive")
        lit: Rx.running
        lamp: Rx.receiving ? Theme.good : Theme.warning
    }
    Entry {
        text: qsTr("Transmit")
        lit: App.running
        lamp: App.onAir ? Theme.onAir : Theme.warning
    }
    Entry {
        text: qsTr("Settings")
    }
}
