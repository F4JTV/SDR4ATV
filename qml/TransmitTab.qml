import QtQuick
import QtQuick.Layouts

// Desktop: three columns of cards above the signal panel.
ColumnLayout {
    spacing: Theme.spacing

    RowLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        spacing: Theme.spacing

        PanelColumn {
            Layout.preferredWidth: 420
            SourcePanel {}
            PreviewCard {}
            TeletextPanel {}
        }
        PanelColumn {
            Layout.preferredWidth: 480
            RfPanel {}
            EncodingPanel {}
        }
        PanelColumn {
            Layout.preferredWidth: 500
            ModulationPanel {}
            ServicePanel {}
        }
    }

    StatusPanel {}
}
