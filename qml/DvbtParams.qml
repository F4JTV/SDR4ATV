import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

FormGrid {
    FormLabel {
        text: qsTr("Bandwidth")
    }
    SettingCombo {
        key: "bandwidthMHz"
        model: ["125 kHz", "150 kHz", "250 kHz", "333 kHz", "500 kHz", "1 MHz", "2 MHz", "3 MHz", "4 MHz"]
        values: [0.125, 0.15, 0.25, 0.333, 0.5, 1.0, 2.0, 3.0, 4.0]
    }

    FormLabel {
        text: qsTr("FFT mode")
    }
    SettingCombo {
        key: "dvbtFft"
        model: ["2K", "8K"]
    }

    FormLabel {
        text: qsTr("Constellation")
    }
    SettingCombo {
        key: "dvbtCons"
        model: ["QPSK", "16-QAM", "64-QAM"]
    }

    FormLabel {
        text: qsTr("Code rate")
    }
    SettingCombo {
        key: "dvbtRate"
        model: ["1/2", "2/3", "3/4", "5/6", "7/8"]
    }

    FormLabel {
        text: qsTr("Guard interval")
    }
    SettingCombo {
        key: "dvbtGuard"
        model: ["1/32", "1/16", "1/8", "1/4"]
    }

    FormLabel {
        text: qsTr("Cell ID (TPS)")
    }
    SettingNumber {
        key: "dvbtCellId"
        hex: true
    }
}
