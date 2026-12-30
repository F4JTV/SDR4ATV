import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

Card {
    title: qsTr("Interface")

    FormGrid {
        FormLabel {
            text: qsTr("Language")
        }
        SettingCombo {
            key: "language"
            model: [qsTr("As the system"), "English", "Français"]
            values: ["", "en", "fr"]
        }

        FormLabel {
            text: qsTr("Sound output")
        }
        SettingCombo {
            key: "rxAudioDevice"
            enabled: !Rx.running
            model: Rx.audioOutputs.map(d => d.name)
            values: Rx.audioOutputs.map(d => d.id)
        }

        FormLabel {
            visible: App.platformName !== "android"
            text: qsTr("Recordings")
        }
        SettingText {
            visible: App.platformName !== "android"
            key: "rxDirectory"
        }
    }
}
