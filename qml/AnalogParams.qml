import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

// Analogue TV: system, colour, sound and the data carried in the VBI.
FormGrid {
    id: grid

    readonly property bool fm: App.settings.anaSystem === 2

    FormLabel {
        text: qsTr("System")
    }
    SettingCombo {
        key: "anaSystem"
        model: [qsTr("FM-ATV (PAL, frequency-modulated video)"), qsTr("AM-ATV (PAL B/G, negative modulation)")]
        values: [2, 0]
    }

    FormLabel {
        text: qsTr("Colour")
    }
    SettingSwitch {
        key: "anaColour"
        text: qsTr("PAL (4.43361875 MHz subcarrier)")
    }

    FormLabel {
        visible: grid.fm
        text: qsTr("Video deviation")
    }
    SettingCombo {
        visible: grid.fm
        key: "anaFmDeviationMHz"
        model: [qsTr("4 MHz/V"), qsTr("6 MHz/V"), qsTr("8 MHz/V (ITU-R F.276)"), qsTr("12 MHz/V")]
        values: [4.0, 6.0, 8.0, 12.0]
        ToolTip.visible: hovered
        ToolTip.text: qsTr("Peak-to-peak deviation for the 1 V video signal at the cross-over frequency of the CCIR 405-1 pre-emphasis (1.5 MHz); 3.5 times less at low frequencies")
    }

    FormLabel {
        text: qsTr("Sound")
    }
    SettingCombo {
        visible: grid.fm
        key: "anaFmSubcarrierMHz"
        model: [qsTr("FM subcarrier 5.5 MHz"), qsTr("FM subcarrier 6.0 MHz"), qsTr("FM subcarrier 6.5 MHz")]
        values: [5.5, 6.0, 6.5]
    }
    Label {
        visible: !grid.fm
        Layout.fillWidth: true
        color: Theme.textDim
        elide: App.mobile ? Text.ElideNone : Text.ElideRight
        wrapMode: App.mobile ? Text.Wrap : Text.NoWrap
        text: qsTr("FM mono, carrier at +5.5 MHz, 50 µs")
    }

    FormLabel {
        text: qsTr("Picture")
    }
    SettingCombo {
        key: "anaWide"
        model: [qsTr("4:3"), qsTr("16:9 anamorphic")]
        values: [false, true]
    }

    FormLabel {
        text: qsTr("WSS (line 23)")
    }
    SettingSwitch {
        key: "anaWss"
        text: App.settings.anaWide ? qsTr("Signals 16:9 full format") : qsTr("Signals 4:3 full format")
    }
}
