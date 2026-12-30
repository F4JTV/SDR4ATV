import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// One stage of the reception: grey, then green once reached.
Rectangle {
    id: lamp

    property string text
    property bool on: false

    Layout.fillWidth: true
    implicitHeight: 24
    radius: 4
    color: on ? "#12331f" : Theme.field
    border.color: on ? Theme.good : Theme.panelBorder

    Label {
        anchors.centerIn: parent
        width: parent.width - 6
        horizontalAlignment: Text.AlignHCenter
        elide: Text.ElideRight
        text: lamp.text
        font.pixelSize: Theme.smallSize
        font.bold: lamp.on
        color: lamp.on ? Theme.good : Theme.textFaint
    }
}
