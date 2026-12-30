import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import SDR4ATV.Backend

// Import and export of .tti files.
RowLayout {
    id: files

    readonly property var filters: [qsTr("Teletext pages (*.tti *.ttix)"), qsTr("All files (*)")]

    spacing: 6

    Button {
        Layout.fillWidth: true
        focusPolicy: Qt.NoFocus
        text: qsTr("Import…")
        onClicked: importDialog.open()
    }
    Button {
        Layout.fillWidth: true
        focusPolicy: Qt.NoFocus
        text: qsTr("Export…")
        onClicked: exportDialog.open()
    }
    FileDialog {
        id: importDialog
        title: qsTr("Import teletext pages")
        nameFilters: files.filters
        onAccepted: App.teletext.importFile(selectedFile)
    }
    FileDialog {
        id: exportDialog
        title: qsTr("Export all the pages")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "tti"
        nameFilters: files.filters
        onAccepted: App.teletext.exportFile(selectedFile)
    }
}
