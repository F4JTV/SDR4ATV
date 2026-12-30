import QtQuick
import QtQuick.Layouts
import SDR4ATV.Backend

// Fields and keys side by side; on a phone too narrow for their texts, one
// under the other. A field whose text can be anything (a list, an address)
// says what it wants with Layout.preferredWidth.
GridLayout {
    id: row

    readonly property var shown: Array.from(children).filter(c => c.visible)
    readonly property real wanted: shown.reduce((sum, c) => sum + (c.Layout.preferredWidth > 0 ? c.Layout.preferredWidth : c.implicitWidth), 0)
                                   + columnSpacing * (shown.length - 1)
    // (the keys of the touch style make their text a little smaller by themselves)
    readonly property bool stacked: App.mobile && width > 0 && width < wanted * 0.92

    Layout.fillWidth: true
    // (all the children: none is "visible" in a page that is not shown)
    columns: stacked ? 1 : Math.max(1, children.length)
    columnSpacing: 6
    rowSpacing: 6
}
