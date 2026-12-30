import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

// Key of the editor. It leaves the keyboard to the page.
Button {
    property string tip: ""

    focusPolicy: Qt.NoFocus
    palette.button: checked ? "#2b5a70" : "#262b33"
    Layout.fillWidth: true
    ToolTip.visible: hovered && tip.length > 0 && !App.mobile
    ToolTip.delay: 500
    ToolTip.text: tip
}
