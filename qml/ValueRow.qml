import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

// Name on the left, figure on the right.
RowLayout {
    id: row

    property string name
    property string value
    property color valueColor: Theme.text

    Layout.fillWidth: true
    spacing: 8

    Label {
        text: row.name
        color: Theme.textDim
        font.pixelSize: Theme.smallSize
    }
    Label {
        Layout.fillWidth: true
        horizontalAlignment: Text.AlignRight
        elide: App.mobile ? Text.ElideNone : Text.ElideLeft
        wrapMode: App.mobile ? Text.Wrap : Text.NoWrap
        text: row.value
        color: row.valueColor
        font.family: Theme.monoFamily
        font.pixelSize: Theme.smallSize
    }
}
