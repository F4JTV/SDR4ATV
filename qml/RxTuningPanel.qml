import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

// What to receive, and where.
Card {
    id: panel

    readonly property bool converter: App.settings.rxLoMHz > 0
    readonly property bool file: App.settings.rxRadio === 4
    readonly property bool terrestrial: App.settings.rxMode === 3
    readonly property bool analogue: App.settings.rxMode === 4

    title: qsTr("Tuning")
    headerItems: [
        PresetMenu {
            visible: !App.mobile
            enabled: true
            model: Rx.presets
            displayText: qsTr("Load a preset…")
            onActivated: index => Rx.applyPreset(index)
        }
    ]

    PresetMenu {
        visible: App.mobile
        Layout.fillWidth: true
        enabled: true
        model: Rx.presets
        displayText: qsTr("Load a preset…")
        onActivated: index => Rx.applyPreset(index)
    }

    SettingTabBar {
        key: "rxMode"
        labels: [qsTr("DVB-S / S2"), "DVB-S", "DVB-S2", qsTr("DVB-T / T2"), "ATV"]
    }

    FormGrid {
        FormLabel {
            text: qsTr("Frequency (MHz)")
        }
        SettingNumber {
            key: "rxFreqMHz"
            decimals: 3
            minimum: 0.1
            maximum: 50000
        }

        FormLabel {
            text: qsTr("Converter LO (MHz)")
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            SettingNumber {
                key: "rxLoMHz"
                decimals: 3
                maximum: 50000
            }
            Label {
                color: Theme.textFaint
                text: panel.converter ? "" : qsTr("0 = none")
            }
        }
        Note {
            visible: panel.converter
            text: qsTr("Local oscillator of the LNB or of the converter: the radio is tuned to %1 MHz.").arg(Number(Rx.radioFrequencyHz / 1e6).toFixed(3))
        }

        FormLabel {
            visible: panel.analogue
            text: qsTr("System")
        }
        SettingCombo {
            visible: panel.analogue
            key: "rxAnaSystem"
            model: ["FM-ATV, PAL", "AM-ATV, PAL B/G"]
            values: [2, 0]
        }
        FormLabel {
            visible: panel.analogue
            text: qsTr("Sound carrier")
        }
        SettingCombo {
            visible: panel.analogue
            key: "rxAnaSoundMHz"
            model: [qsTr("Auto"), "5.5 MHz", "6.0 MHz", "6.5 MHz"]
            values: [0, 5.5, 6, 6.5]
        }
        Note {
            visible: panel.analogue
            text: App.settings.rxAnaSystem === 0 ? qsTr("The frequency is the one of the vision carrier.") : qsTr("The frequency is the middle of the signal.")
        }

        FormLabel {
            visible: panel.terrestrial
            text: qsTr("Channel width")
        }
        SettingCombo {
            visible: panel.terrestrial
            key: "rxWidthMHz"
            model: [qsTr("Auto, from the spectrum"), "125 kHz", "150 kHz", "250 kHz", "333 kHz", "500 kHz", "1 MHz", qsTr("1.7 MHz (DVB-T2)"), "2 MHz", "3 MHz", "4 MHz", "5 MHz", "6 MHz", "7 MHz", "8 MHz"]
            values: [0, 0.125, 0.15, 0.25, 0.333, 0.5, 1, 1.7, 2, 3, 4, 5, 6, 7, 8]
        }

        FormLabel {
            visible: !panel.terrestrial && !panel.analogue
            text: qsTr("Symbol rate")
        }
        KeyRow {
            visible: !panel.terrestrial && !panel.analogue
            CheckBox {
                id: automatic
                text: qsTr("Auto")
                checked: App.settings.rxSymbolRateKs === 0
                onToggled: App.settings.rxSymbolRateKs = checked ? 0 : Math.round((Rx.stats.symbolRate || 333000) / 1000)
            }
            SettingNumber {
                key: "rxSymbolRateKs"
                visible: !automatic.checked
                Layout.preferredWidth: App.mobile ? 100 : -1
                minimum: 20
                maximum: 15000
                decimals: 1
            }
            Label {
                visible: automatic.checked
                Layout.fillWidth: true
                color: Theme.textFaint
                Layout.preferredWidth: App.mobile ? 70 : -1
                elide: App.mobile ? Text.ElideNone : Text.ElideRight
                wrapMode: App.mobile ? Text.Wrap : Text.NoWrap
                text: qsTr("from the spectrum")
            }
            ComboBox {
                Layout.preferredWidth: App.mobile ? 104 : 96
                implicitWidth: App.mobile ? 104 : 96
                displayText: qsTr("kS/s…")
                model: ["66", "125", "250", "333", "500", "1000", "1500", "2000", "4000"]
                onActivated: index => App.settings.rxSymbolRateKs = Number(model[index])
            }
        }

        FormLabel {
            visible: !panel.file
            text: qsTr("Span")
        }
        SettingCombo {
            visible: !panel.file
            key: "rxSpanMHz"
            enabled: !Rx.running
            model: [qsTr("Automatic (%1 MHz)").arg(Rx.plannedSpanHz / 1e6)].concat(Rx.spans.map(r => qsTr("%1 MHz").arg(r)))
            values: [0].concat(Rx.spans)
        }
        Note {
            text: Rx.tuningHint
            color: Theme.warning
        }
    }

    Rectangle {
        Layout.fillWidth: true
        implicitHeight: 1
        color: Theme.panelBorder
    }

    RxGainControls {}
}
