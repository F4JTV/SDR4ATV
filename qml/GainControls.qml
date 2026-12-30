import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

// Level controls, adjustable during transmission.
FormGrid {
    id: grid

    readonly property bool amp: App.settings.ampEnabled
    readonly property bool ana: App.analog
    readonly property bool pluto: App.pluto
    readonly property bool lime: App.settings.outputMode === 3
    readonly property bool bladerf: App.settings.outputMode === 4
    readonly property bool hackrf: App.settings.outputMode === 0

    FormLabel {
        visible: grid.lime
        text: qsTr("TX gain")
    }
    LevelRow {
        visible: grid.lime
        key: "limeGainDb"
        from: 0
        to: 73
        stepSize: 1
    }

    FormLabel {
        visible: grid.bladerf
        text: qsTr("TX gain")
    }
    LevelRow {
        visible: grid.bladerf
        key: "bladerfGainDb"
        from: 0
        to: 66
        stepSize: 1
    }

    FormLabel {
        visible: grid.hackrf
        text: qsTr("TX gain")
    }
    LevelRow {
        visible: grid.hackrf
        key: "txGain"
        from: 0
        to: 47
        stepSize: 1
    }

    FormLabel {
        visible: grid.pluto
        text: qsTr("TX level")
    }
    LevelRow {
        visible: grid.pluto
        key: "plutoGainDb"
        from: -89.75
        to: 0
        stepSize: 0.25
        decimals: 2
    }

    FormLabel {
        visible: grid.hackrf
        text: qsTr("RF amplifier")
    }
    RowLayout {
        visible: grid.hackrf
        Layout.fillWidth: true
        SettingSwitch {
            key: "ampEnabled"
            text: ""
            Layout.fillWidth: false
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: grid.amp ? Theme.warning : Theme.textFaint
            font.pixelSize: Theme.smallSize
            text: grid.amp ? qsTr("+14 dB: check what follows the radio")
                           : qsTr("Off (+14 dB when enabled)")
        }
    }

    FormLabel {
        text: qsTr("Digital back-off")
    }
    // Analogue: the level is set on the signal peak (sync tips or peak
    // white), so 0 dB is full scale; digital: on the RMS level. Two settings.
    LevelRow {
        visible: grid.ana
        key: "anaBackoffDb"
        from: 0
        to: 20
        stepSize: 0.5
        keyStep: 0.5
        decimals: 1
    }
    LevelRow {
        visible: !grid.ana
        key: "backoffDb"
        from: 6
        to: 24
        stepSize: 0.5
        keyStep: 0.5
        decimals: 1
    }

    Label {
        Layout.columnSpan: Theme.stackedForms ? 1 : 2
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        color: Theme.textFaint
        font.pixelSize: Theme.smallSize
        text: (grid.ana ? qsTr("Analogue back-off is counted from the signal peak (0 dB: full scale). ") : "")
              + (grid.pluto
                 ? qsTr("The Pluto delivers up to about +7 dBm at 0 dB: raise the level from the bottom. Level and back-off can be changed on air.")
                 : qsTr("Raise the gain from 0 dB. Gain and back-off can be changed on air.")) + " "
              + qsTr("On a cable to a receiver, put at least 40 dB of attenuators in between.")
    }
}
