import QtQuick
import QtQuick.Controls
import SDR4ATV.Backend

// Short notice over the interface ("Saved: ..."), gone after a few seconds.
Rectangle {
    id: toast

    property string text

    anchors.horizontalCenter: parent.horizontalCenter
    anchors.bottom: parent.bottom
    anchors.bottomMargin: App.mobile ? 92 : 24
    width: Math.min(parent.width - 32, label.width + 40)
    height: label.height + 20
    visible: text.length > 0
    radius: Theme.radius
    color: "#10231a"
    border.color: Theme.good

    Label {
        id: label
        anchors.centerIn: parent
        width: Math.min(Math.ceil(metrics.advanceWidth(toast.text)) + 2, toast.parent.width - 72)
        wrapMode: Text.Wrap
        text: toast.text
        color: "#c9f7d8"
    }
    FontMetrics {
        id: metrics
        font: label.font
    }
    TapHandler {
        onTapped: toast.text = ""
    }
    Connections {
        target: Rx
        function onMessage(text) {
            toast.text = text;
            hide.restart();
        }
    }
    Timer {
        id: hide
        interval: 6000
        onTriggered: toast.text = ""
    }
}
