import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

// Which of the connected radios of one kind: the first one, or a serial number.
KeyRow {
    id: row

    required property string key
    property var devices: []
    property var refresh: () => {
        App.refreshDevices();
        Rx.refreshDevices();
    }

    // the end of a long serial number (32 figures for a HackRF) tells enough
    function shortSerial(serial) {
        return serial.length > 12 ? "…" + serial.slice(-8) : serial;
    }

    SettingCombo {
        Layout.preferredWidth: App.mobile ? 190 : -1
        key: row.key
        model: [row.devices.length > 0 ? qsTr("First available") : qsTr("First available (none found)")].concat(row.devices.map(d => d.name))
        values: [""].concat(row.devices.map(d => d.serial))
        displayText: currentIndex < 0 ? qsTr("Not connected: %1").arg(row.shortSerial(App.settings[row.key])) : currentText
    }
    Button {
        Layout.minimumWidth: implicitWidth
        Layout.fillWidth: row.stacked
        text: qsTr("Refresh")
        onClicked: row.refresh()
    }
}
