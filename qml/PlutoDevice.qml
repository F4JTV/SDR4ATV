import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

// Which Pluto or Pluto+, over USB or over the network.
GridLayout {
    id: box

    required property string deviceKey
    required property string addressKey
    property bool transmitter: false
    property bool busy: false
    readonly property bool network: App.settings[deviceKey] === "network"
    readonly property var info: App.plutoInfo
    readonly property bool known: (info.maxHz ?? 0) > 0
    readonly property bool outside: transmitter && known && (App.radioFrequencyHz < info.minHz || App.radioFrequencyHz > info.maxHz)

    columns: 2
    columnSpacing: 5
    rowSpacing: 6

    SettingCombo {
        Layout.columnSpan: box.network ? 2 : 1
        key: box.deviceKey
        model: [qsTr("USB, first available")].concat(App.plutoDevices.map(d => d.name)).concat([qsTr("Network (Ethernet)")])
        values: [""].concat(App.plutoDevices.map(d => d.serial)).concat(["network"])
    }
    Button {
        Layout.minimumWidth: implicitWidth
        visible: !box.network
        text: qsTr("Refresh")
        onClicked: App.refreshDevices()
    }

    SettingText {
        visible: box.network
        key: box.addressKey
        placeholderText: qsTr("192.168.2.1 or pluto.local")
        inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText | Qt.ImhUrlCharactersOnly
    }
    Label {
        Layout.fillWidth: true
        visible: !box.network
        elide: App.mobile ? Text.ElideNone : Text.ElideRight
        wrapMode: App.mobile ? Text.Wrap : Text.NoWrap
        color: Theme.textFaint
        font.pixelSize: Theme.smallSize
        text: qsTr("Up to 6 MHz over USB")
    }
    Button {
        Layout.minimumWidth: implicitWidth
        Layout.alignment: Qt.AlignRight
        enabled: !box.busy && !box.info.busy
        text: box.info.busy ? qsTr("Checking…") : qsTr("Check")
        onClicked: App.checkPluto(box.deviceKey, box.addressKey)
    }

    Label {
        Layout.columnSpan: 2
        Layout.fillWidth: true
        visible: text.length > 0
        wrapMode: Text.Wrap
        color: box.info.error || box.outside ? Theme.warning : Theme.good
        font.pixelSize: Theme.smallSize
        text: (box.info.key ?? box.deviceKey) !== box.deviceKey ? ""
              : box.info.error ? box.info.error
              : !box.known ? ""
              : box.outside ? qsTr("%1, firmware %2, %3 to %4 MHz: the selected frequency is outside")
                              .arg(box.info.model).arg(box.info.firmware)
                              .arg(Math.round(box.info.minHz / 1e6)).arg(Math.round(box.info.maxHz / 1e6))
              : qsTr("%1, firmware %2, %3 to %4 MHz")
                .arg(box.info.model).arg(box.info.firmware)
                .arg(Math.round(box.info.minHz / 1e6)).arg(Math.round(box.info.maxHz / 1e6))
    }

    Label {
        Layout.columnSpan: 2
        Layout.fillWidth: true
        visible: box.transmitter && text.length > 0
        wrapMode: Text.Wrap
        color: App.linkTooSlow ? Theme.warning : Theme.textFaint
        font.pixelSize: Theme.smallSize
        text: App.linkHint
    }
}
