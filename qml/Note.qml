import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Small explanation under a control, over the whole width of a form.
Label {
    Layout.columnSpan: Theme.stackedForms ? 1 : 2
    Layout.fillWidth: true
    visible: text.length > 0
    wrapMode: Text.Wrap
    color: Theme.textFaint
    font.pixelSize: Theme.smallSize
}
