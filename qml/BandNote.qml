import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

// What the band plan says of the signal that is about to be transmitted. It
// warns, it does not forbid.
Rectangle {
    id: box

    readonly property var check: App.bandCheck
    readonly property int level: check.level ?? 0

    Layout.fillWidth: true
    implicitHeight: row.implicitHeight + 14
    radius: 4
    color: level === 2 ? "#3a1416" : level === 1 ? "#33260c" : "#10231a"
    border.color: level === 2 ? Theme.onAir : level === 1 ? Theme.warning : "#1f5a3a"

    RowLayout {
        id: row
        anchors.fill: parent
        anchors.margins: 7
        anchors.leftMargin: 10
        spacing: 10

        Rectangle {
            implicitWidth: 8
            implicitHeight: 8
            radius: 4
            color: box.level === 2 ? Theme.onAir : box.level === 1 ? Theme.warning : Theme.good
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.pixelSize: Theme.smallSize
            text: box.check.text ?? ""
        }
    }
}
