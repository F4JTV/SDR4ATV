import QtQuick
import QtQuick.Controls
import SDR4ATV.Backend

// Drop-down list used as a menu: it applies an entry but never shows one as
// the current choice.
ComboBox {
    id: menu

    // wide enough for the longest entry, in the font of the system
    readonly property real longest: Array.from(model ?? []).reduce((w, text) => Math.max(w, metrics.advanceWidth(text)), 0)
    readonly property real listWidth: Math.min(Math.max(width, longest + 44), (Window.width || 1200) - 24)

    function clear() {
        currentIndex = -1;
    }

    implicitWidth: Math.max(180, metrics.advanceWidth(displayText) + 44)
    enabled: !App.running
    currentIndex: -1
    onActivated: Qt.callLater(clear)
    onModelChanged: Qt.callLater(clear)

    FontMetrics {
        id: metrics
        font: menu.font
    }

    // desktop: the entries are wider than the button, which stands at the right
    // of its card: the list grows to the left. (The touch style opens its list
    // over the whole width of the screen by itself.)
    Binding {
        target: menu.popup
        property: "width"
        value: menu.listWidth
        when: !App.mobile
    }
    Binding {
        target: menu.popup
        property: "x"
        value: menu.width - menu.listWidth
        when: !App.mobile
    }
}
