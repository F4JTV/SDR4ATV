import QtQuick
import QtQuick.Layouts

// Desktop: picture and spectrum on the left, tuning and figures on the right.
RowLayout {
    spacing: Theme.spacing

    ColumnLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        spacing: Theme.spacing

        VideoCard {
            Layout.fillHeight: true
            Layout.preferredHeight: 520
        }
        RxSpectrumCard {
            Layout.fillHeight: true
            Layout.preferredHeight: 270
        }
    }
    PanelColumn {
        Layout.fillWidth: false
        Layout.preferredWidth: 452
        RxTuningPanel {}
        RxSignalPanel {}
        RxServicePanel {}
    }
}
