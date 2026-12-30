import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

// Gain of the receiving radio, adjustable during the reception.
FormGrid {
    id: grid

    readonly property int radio: App.settings.rxRadio
    readonly property real level: Rx.stats.levelDb ?? -120
    readonly property bool airspy: radio === 5 || radio === 6 // or HydraSDR
    readonly property bool overload: Rx.running && radio !== 4 && ((Rx.stats.clip ?? 0) > 1e-3 || level > -6)

    // HackRF
    FormLabel {
        visible: grid.radio === 0
        text: qsTr("LNA gain")
    }
    LevelRow {
        visible: grid.radio === 0
        key: "rxHackrfLna"
        from: 0
        to: 40
        stepSize: 8
        keyStep: 8
    }
    FormLabel {
        visible: grid.radio === 0
        text: qsTr("VGA gain")
    }
    LevelRow {
        visible: grid.radio === 0
        key: "rxHackrfVga"
        from: 0
        to: 62
        stepSize: 2
        keyStep: 2
    }
    FormLabel {
        visible: grid.radio === 0
        text: qsTr("RF amplifier")
    }
    SettingSwitch {
        visible: grid.radio === 0
        key: "rxHackrfAmp"
        text: qsTr("+11 dB, only for weak signals")
    }

    // Pluto
    FormLabel {
        visible: grid.radio === 1
        text: qsTr("Gain")
    }
    GridLayout {
        visible: grid.radio === 1
        Layout.fillWidth: true
        columns: Theme.stackedForms ? 1 : 2
        rowSpacing: 0
        SettingSwitch {
            key: "rxPlutoAgc"
            Layout.fillWidth: false
            text: qsTr("Auto")
        }
        LevelRow {
            enabled: !App.settings.rxPlutoAgc
            key: "rxPlutoGain"
            from: 0
            to: 73
            stepSize: 1
        }
    }

    // LimeSDR
    FormLabel {
        visible: grid.radio === 2
        text: qsTr("Gain")
    }
    LevelRow {
        visible: grid.radio === 2
        key: "rxLimeGain"
        from: 0
        to: 73
        stepSize: 1
    }

    // RTL-SDR
    FormLabel {
        visible: grid.radio === 3
        text: qsTr("Gain")
    }
    GridLayout {
        visible: grid.radio === 3
        Layout.fillWidth: true
        columns: Theme.stackedForms ? 1 : 2
        rowSpacing: 0
        SettingSwitch {
            key: "rxRtlAgc"
            Layout.fillWidth: false
            text: qsTr("Auto")
        }
        LevelRow {
            enabled: !App.settings.rxRtlAgc
            key: "rxRtlGain"
            from: 0
            to: 50
            stepSize: 1
        }
    }

    // Airspy, HydraSDR
    FormLabel {
        visible: grid.airspy
        text: qsTr("Gain")
    }
    LevelRow {
        visible: grid.airspy
        key: grid.radio === 6 ? "rxHydraGain" : "rxAirspyGain"
        from: 0
        to: 21
        stepSize: 1
        steps: true
    }
    FormLabel {
        visible: grid.airspy
        text: qsTr("Gain set for")
    }
    SettingCombo {
        visible: grid.airspy
        key: grid.radio === 6 ? "rxHydraSensitive" : "rxAirspySensitive"
        model: [qsTr("Linearity: strong signals nearby"), qsTr("Sensitivity: weak signals")]
        values: [false, true]
    }

    // SDRplay
    FormLabel {
        visible: grid.radio === 7
        text: qsTr("Preamplifier")
    }
    LevelRow {
        visible: grid.radio === 7
        key: "rxSdrplayLna"
        from: 0
        to: 9
        stepSize: 1
        steps: true
    }
    FormLabel {
        visible: grid.radio === 7
        text: qsTr("IF gain")
    }
    GridLayout {
        visible: grid.radio === 7
        Layout.fillWidth: true
        columns: Theme.stackedForms ? 1 : 2
        rowSpacing: 0
        SettingSwitch {
            key: "rxSdrplayAgc"
            Layout.fillWidth: false
            text: qsTr("Auto")
        }
        LevelRow {
            enabled: !App.settings.rxSdrplayAgc
            key: "rxSdrplayGain"
            from: 0
            to: 39
            stepSize: 1
        }
    }

    // Fobos SDR
    FormLabel {
        visible: grid.radio === 8
        text: qsTr("Preamplifier")
    }
    LevelRow {
        visible: grid.radio === 8
        key: "rxFobosLna"
        from: 0
        to: 3
        stepSize: 1
        steps: true
    }
    FormLabel {
        visible: grid.radio === 8
        text: qsTr("Gain")
    }
    LevelRow {
        visible: grid.radio === 8
        key: "rxFobosGain"
        from: 0
        to: 31
        stepSize: 1
        steps: true
    }

    // bladeRF
    FormLabel {
        visible: grid.radio === 9
        text: qsTr("Gain")
    }
    GridLayout {
        visible: grid.radio === 9
        Layout.fillWidth: true
        columns: Theme.stackedForms ? 1 : 2
        rowSpacing: 0
        SettingSwitch {
            key: "rxBladerfAgc"
            Layout.fillWidth: false
            text: qsTr("Auto")
        }
        LevelRow {
            enabled: !App.settings.rxBladerfAgc
            key: "rxBladerfGain"
            from: 0
            to: 60
            stepSize: 1
        }
    }

    Meter {
        Layout.columnSpan: Theme.stackedForms ? 1 : 2
        label: qsTr("Input level")
        value: Rx.running ? (grid.level + 70) / 70 : 0
        valueText: !Rx.running ? "—" : grid.overload ? qsTr("too strong: %1 dB").arg(grid.level.toFixed(0)) : qsTr("%1 dB").arg(grid.level.toFixed(0))
        barColor: grid.overload ? Theme.onAir : grid.level > -45 ? Theme.good : Theme.warning
    }
}
