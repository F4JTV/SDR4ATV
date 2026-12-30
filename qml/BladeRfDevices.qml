import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

// Which bladeRF, and what to do when its library is missing.
ColumnLayout {
    id: root

    required property string key

    DeviceCombo {
        key: root.key
        devices: Rx.bladerfDevices
    }
    Note {
        color: Theme.warning
        text: Rx.bladerfError
    }
    Button {
        visible: Rx.bladerfError.length > 0
        text: qsTr("Open nuand.com")
        onClicked: Qt.openUrlExternally("https://www.nuand.com/win_installers/")
    }
}
