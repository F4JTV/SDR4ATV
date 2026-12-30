import QtQuick
import QtQuick.Controls
import SDR4ATV.Backend

// Window with the colours of SDR4ATV. The controls take theirs from the window
// they are in.
ApplicationWindow {
    color: Theme.background

    palette.window: Theme.panel
    palette.windowText: Theme.text
    palette.base: Theme.field
    palette.alternateBase: Theme.panel
    palette.text: Theme.text
    palette.placeholderText: Theme.textFaint
    palette.button: "#262b33"
    palette.buttonText: Theme.text
    palette.brightText: "#ffffff"
    palette.highlight: Theme.accent
    palette.highlightedText: "#0a0c10"
    palette.light: "#3c424e"
    palette.midlight: "#303640"
    palette.mid: "#22262e"
    palette.dark: "#0e1014"
    palette.shadow: "#000000"
    palette.toolTipBase: Theme.field
    palette.toolTipText: Theme.text
    palette.disabled.text: Theme.textFaint
    palette.disabled.windowText: Theme.textFaint
    palette.disabled.buttonText: Theme.textFaint

    Component.onCompleted: {
        if (App.mobile)
            font.pixelSize = 16;
    }
}
