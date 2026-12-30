import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

// Frequency and level. The radio itself is chosen in the settings.
Card {
    id: panel

    readonly property bool fileOutput: App.settings.outputMode === 1
    readonly property bool ana: App.analog
    readonly property bool fmAtv: ana && App.settings.anaSystem === 2
    readonly property var carriers: App.analogCarriers

    title: qsTr("RF output")
    headerItems: [
        Label {
            color: Theme.textDim
            font.pixelSize: Theme.smallSize
            text: ["HackRF", qsTr("IQ file"), "Pluto", "LimeSDR", "bladeRF"][App.settings.outputMode] ?? ""
        }
    ]

    FormGrid {
        enabled: !App.running

        FormLabel {
            text: panel.ana && !panel.fmAtv ? qsTr("Vision carrier (MHz)") : qsTr("Frequency (MHz)")
        }
        SettingNumber {
            key: "txFreqMHz"
            decimals: 3
            minimum: 1
            maximum: 50000
        }
        Note {
            // one text for both remarks: two notes that appear together can
            // keep each other's height
            readonly property string sound: panel.fmAtv
                  ? qsTr("Sound subcarrier %1 MHz · about %2 MHz wide")
                    .arg(Number(App.settings.anaFmSubcarrierMHz).toFixed(2)).arg(Number(App.bandwidthHz / 1e6).toFixed(0))
                  : qsTr("Sound carrier at %1 MHz").arg(Number(panel.carriers.sound / 1e6).toFixed(3))
            readonly property string transverter: qsTr("Through a transverter (LO %1 MHz): the radio transmits on %2 MHz.")
                  .arg(App.settings.txLoMHz).arg(Number(App.radioFrequencyHz / 1e6).toFixed(3))

            text: [panel.ana ? sound : "", App.settings.txLoMHz > 0 ? transverter : ""].filter(t => t).join("\n")
        }
    }

    BandNote {}

    Note {
        visible: App.pluto && App.linkHint.length > 0
        color: App.linkTooSlow ? Theme.warning : Theme.textFaint
        text: App.linkHint
    }

    Rectangle {
        Layout.fillWidth: true
        implicitHeight: 1
        color: Theme.panelBorder
    }

    GainControls {}
}
