import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

Card {
    id: panel

    readonly property int standard: App.settings.standard
    readonly property var order: [3, 2, 0, 1, 4]

    component Presets: PresetMenu {
        model: App.amateurPresets
        displayText: qsTr("Load a preset…")
        onActivated: index => App.applyAmateurPreset(index)
        ToolTip.visible: hovered && !App.mobile
        ToolTip.text: qsTr("Mode, frequency and encoding at once")
    }

    title: qsTr("Modulation")

    headerItems: [
        Presets {
            visible: !App.mobile
        }
    ]

    Presets {
        visible: App.mobile
        Layout.fillWidth: true
    }

    TabBar {
        id: modes
        Layout.fillWidth: true
        enabled: !App.running
        currentIndex: panel.order.indexOf(panel.standard)

        Repeater {
            model: ["DVB-S2", "DVB-S", "DVB-T", "DVB-T2", "ATV"]
            TabButton {
                required property string modelData
                required property int index
                text: modelData
                onClicked: App.settings.standard = panel.order[index]
            }
        }
    }

    DvbtParams {
        visible: panel.standard === 0
        enabled: !App.running
    }
    Dvbt2Params {
        visible: panel.standard === 1
        enabled: !App.running
    }
    DvbsParams {
        visible: panel.standard === 2
        enabled: !App.running
    }
    Dvbs2Params {
        visible: panel.standard === 3
        enabled: !App.running
    }
    AnalogParams {
        visible: panel.standard === 4
        enabled: !App.running
    }

    ModulationSummary {}
}
