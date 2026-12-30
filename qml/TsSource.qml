import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

FormGrid {
    FormLabel {
        text: qsTr("Transport stream")
    }
    FilePicker {
        key: "tsPath"
        dialogTitle: qsTr("Choose an MPEG-TS file")
        nameFilters: [qsTr("Transport streams (*.ts *.m2ts *.mts *.trp *.tp)"), qsTr("All files (*)")]
    }

    FormLabel {
        text: qsTr("Loop")
    }
    SettingSwitch {
        key: "loop"
    }

    Label {
        Layout.columnSpan: Theme.stackedForms ? 1 : 2
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        color: App.stats.overload || App.stats.reencoded ? Theme.warning : Theme.textFaint
        font.pixelSize: Theme.smallSize
        text: App.stats.overload
              ? qsTr("The stream bitrate is above the channel capacity (%1): choose a more efficient modulation.").arg(App.modInfo.tsBitrateText)
              : App.stats.reencoded
              ? qsTr("This file needs %1 and the channel carries %2: it is encoded again to fit.").arg(App.formatRate(App.stats.inputBitrate)).arg(App.modInfo.tsBitrateText)
              : qsTr("Sent unchanged (tables included) up to %1. A file with a higher bitrate is encoded again to fit.").arg(App.modInfo.tsBitrateText)
    }
}
