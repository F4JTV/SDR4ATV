import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

// Satellite symbol rate in kS/s, with a few common values
KeyRow {
    SettingNumber {
        Layout.preferredWidth: App.mobile ? 100 : -1
        key: "symbolRateKs"
        minimum: 25
        maximum: 10000
        decimals: 3
        Layout.fillWidth: true
    }
    Label {
        text: qsTr("kS/s")
        color: Theme.textDim
    }
    ComboBox {
        implicitWidth: App.mobile ? Math.max(118, implicitContentWidth + leftPadding + rightPadding) : 90
        displayText: qsTr("Common")
        model: ["66", "125", "250", "333", "500", "1000", "1500", "2000", "4000"]
        onActivated: index => App.settings.symbolRateKs = Number(model[index])
    }
}
