import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

Card {
    id: panel

    readonly property bool ana: App.analog

    title: qsTr("Station")
    enabled: !App.running

    FormGrid {
        FormLabel {
            text: qsTr("Callsign")
        }
        SettingText {
            key: "serviceName"
        }
        Note {
            text: panel.ana ? qsTr("Shown on the test pattern and on the teletext pages.")
                            : qsTr("Name of the programme: receivers show it, and it is on the test pattern.")
        }
    }

    FormGrid {
        visible: !panel.ana

        FormLabel {
            text: qsTr("Second line")
        }
        SettingText {
            key: "providerName"
            placeholderText: qsTr("Locator, town, club…")
        }

        FormLabel {
            text: qsTr("Text (EPG)")
        }
        SettingText {
            key: "eventName"
        }
    }

    CheckBox {
        Layout.fillWidth: App.mobile
        visible: !panel.ana
        text: qsTr("Service numbers")
        checked: App.settings.expert
        onToggled: App.settings.expert = checked
    }

    GridLayout {
        visible: !panel.ana && App.settings.expert
        Layout.fillWidth: true
        columns: App.mobile ? 2 : 4
        columnSpacing: 10
        rowSpacing: 6

        FormLabel {
            text: qsTr("Service ID")
            Layout.fillWidth: false
            Layout.topMargin: 0
            Layout.preferredWidth: App.mobile ? 150 : 80
        }
        SettingNumber {
            key: "serviceId"
            minimum: 1
        }
        FormLabel {
            text: qsTr("LCN")
            Layout.fillWidth: false
            Layout.topMargin: 0
            Layout.preferredWidth: App.mobile ? 150 : 80
        }
        SettingNumber {
            key: "lcn"
            minimum: 0
            maximum: 1023
        }

        FormLabel {
            text: qsTr("Orig. network")
            Layout.fillWidth: false
            Layout.topMargin: 0
            Layout.preferredWidth: App.mobile ? 150 : 80
        }
        SettingNumber {
            key: "onid"
            hex: true
        }
        FormLabel {
            text: qsTr("Network ID")
            Layout.fillWidth: false
            Layout.topMargin: 0
            Layout.preferredWidth: App.mobile ? 150 : 80
        }
        SettingNumber {
            key: "networkId"
            hex: true
        }

        FormLabel {
            text: qsTr("TS ID")
            Layout.fillWidth: false
            Layout.topMargin: 0
            Layout.preferredWidth: App.mobile ? 150 : 80
        }
        SettingNumber {
            key: "tsid"
            hex: true
        }
        Item {
            visible: !App.mobile
            Layout.columnSpan: 2
        }
    }
}
