import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

// TabBar that selects an integer setting (the tab index).
TabBar {
    id: bar

    required property string key
    property var labels: []
    property var disabledIndexes: []
    // on a phone, each tab takes a share of the width according to its text
    readonly property real textWidth: {
        let sum = 0;
        for (let i = 0; i < count; i++)
            sum += itemAt(i)?.wanted ?? 0;
        return sum;
    }

    Layout.fillWidth: true
    implicitWidth: 200 // not from the tabs, whose widths come from this one
    currentIndex: App.settings[key]

    Repeater {
        model: bar.labels
        TabButton {
            required property string modelData
            required property int index
            readonly property real wanted: Math.max(40, implicitContentWidth + 6)

            width: (bar.availableWidth - bar.spacing * (bar.count - 1)) * (App.mobile && bar.textWidth > 0 ? wanted / bar.textWidth : 1 / Math.max(1, bar.count))
            text: modelData
            enabled: bar.disabledIndexes.indexOf(index) < 0
            onClicked: App.settings[bar.key] = index
        }
    }
}
