import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

// Small labelled bar gauge (0..1).
ColumnLayout {
    id: meter

    property string label
    property real value: 0
    property string valueText
    property color barColor: Theme.accent

    Layout.fillWidth: true
    spacing: 3

    RowLayout {
        Layout.fillWidth: true
        Label {
            Layout.fillWidth: true
            elide: Text.ElideRight
            text: meter.label
            color: Theme.textDim
            font.pixelSize: Theme.smallSize
        }
        Label {
            text: meter.valueText
            font.family: Theme.monoFamily
            font.pixelSize: Theme.smallSize
        }
    }
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: App.mobile ? 8 : 5
        radius: 2
        color: Theme.field
        Rectangle {
            width: parent.width * Math.max(0, Math.min(1, meter.value))
            height: parent.height
            radius: 2
            color: meter.barColor
        }
    }
}
