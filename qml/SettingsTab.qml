import QtQuick
import QtQuick.Layouts

// Desktop: one card per radio, side by side, then the rest.
RowLayout {
    spacing: Theme.spacing

    PanelColumn {
        Layout.preferredWidth: 500
        RxRadioPanel {}
    }
    PanelColumn {
        Layout.preferredWidth: 500
        TxRadioPanel {}
    }
    PanelColumn {
        Layout.preferredWidth: 400
        InterfacePanel {}
        AboutPanel {}
    }
}
