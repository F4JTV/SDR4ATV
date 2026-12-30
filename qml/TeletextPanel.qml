import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

// Teletext on or off for the current mode, and the way to the page editor.
Card {
    id: panel

    readonly property bool replay: !App.analog && App.settings.sourceType === 2
    readonly property string summary: replay ? qsTr("The TS file has its own") : App.teletext.summary

    title: qsTr("Teletext")
    headerItems: [
        Label {
            visible: !App.mobile
            Layout.maximumWidth: panel.width - 230
            elide: Text.ElideRight
            color: Theme.textDim
            font.pixelSize: Theme.smallSize
            text: panel.summary
        },
        Button {
            visible: !App.mobile
            text: qsTr("Edit pages…")
            onClicked: App.teletext.open = true
        }
    ]

    // phones: under the title, over the whole width
    Label {
        visible: App.mobile
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        color: Theme.textDim
        font.pixelSize: Theme.smallSize
        text: panel.summary
    }
    Button {
        visible: App.mobile
        Layout.fillWidth: true
        text: qsTr("Edit pages…")
        onClicked: App.teletext.open = true
    }

    SettingSwitch {
        visible: App.analog
        enabled: !App.running
        key: "anaTeletext"
        text: qsTr("Send on the lines before the picture")
    }
    SettingSwitch {
        visible: !App.analog
        enabled: !App.running && !panel.replay && App.teletextFits
        key: "dvbTeletext"
        text: App.teletextFits || panel.replay
              ? qsTr("Send in the stream (DVB teletext, %1 kbit/s)").arg(Math.round(App.teletextBitrate / 1000))
              : qsTr("Not sent: no bitrate left for teletext in this mode")
    }
}
