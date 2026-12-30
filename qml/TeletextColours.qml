import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

// The colours of teletext as a row of keys. chosen(1..7), 0 for black.
RowLayout {
    id: keys

    property bool black: false
    property int current: -1

    signal chosen(int colour)

    Layout.fillWidth: true
    spacing: App.mobile ? 6 : 4

    Repeater {
        model: [
            { "colour": 7, "name": qsTr("White"), "value": "#ffffff" },
            { "colour": 3, "name": qsTr("Yellow"), "value": "#ffff00" },
            { "colour": 6, "name": qsTr("Cyan"), "value": "#00ffff" },
            { "colour": 2, "name": qsTr("Green"), "value": "#00ff00" },
            { "colour": 5, "name": qsTr("Magenta"), "value": "#ff00ff" },
            { "colour": 1, "name": qsTr("Red"), "value": "#ff0000" },
            { "colour": 4, "name": qsTr("Blue"), "value": "#0000ff" },
            { "colour": 0, "name": qsTr("Black"), "value": "#000000" }
        ]
        delegate: Rectangle {
            id: key

            required property var modelData

            visible: modelData.colour !== 0 || keys.black
            Layout.fillWidth: true
            implicitHeight: App.mobile ? 44 : 26
            radius: 4
            color: modelData.value
            border.width: keys.current === modelData.colour ? 3 : 1
            border.color: keys.current === modelData.colour ? Theme.accent : "#59616e"

            Accessible.role: Accessible.Button
            Accessible.name: modelData.name
            ToolTip.visible: area.containsMouse && !App.mobile
            ToolTip.delay: 500
            ToolTip.text: modelData.name

            MouseArea {
                id: area
                anchors.fill: parent
                hoverEnabled: true
                onClicked: keys.chosen(key.modelData.colour)
            }
        }
    }
}
