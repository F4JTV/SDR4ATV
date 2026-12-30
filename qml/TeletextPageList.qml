import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

// The pages, and the row that adds one.
ColumnLayout {
    id: panel

    readonly property var editor: App.teletext

    signal picked

    spacing: 8

    ListView {
        id: list
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        spacing: 2
        model: panel.editor.pages
        currentIndex: panel.editor.current
        ScrollBar.vertical: ScrollBar {}

        delegate: ItemDelegate {
            id: entry

            required property int index
            required property var modelData

            width: list.width
            height: App.mobile ? 56 : 40
            focusPolicy: Qt.NoFocus
            highlighted: list.currentIndex === index
            onClicked: {
                panel.editor.current = index;
                panel.picked();
            }

            background: Rectangle {
                radius: 4
                color: entry.highlighted ? "#23303a" : entry.hovered ? "#1f242b" : "transparent"
            }
            contentItem: RowLayout {
                spacing: 8
                Label {
                    Layout.preferredWidth: App.mobile ? 62 : 52
                    text: entry.modelData.label
                    font.family: Theme.monoFamily
                    font.bold: true
                    color: !entry.modelData.enabled ? Theme.textFaint : entry.highlighted ? Theme.accent : Theme.text
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    Label {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        text: entry.modelData.description || qsTr("Untitled")
                        color: entry.modelData.enabled ? Theme.text : Theme.textFaint
                    }
                    Label {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        font.pixelSize: Theme.smallSize
                        color: Theme.textFaint
                        visible: text.length > 0
                        text: !entry.modelData.enabled ? qsTr("Not sent")
                                                       : entry.modelData.automatic ? qsTr("Automatic") : ""
                    }
                }
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 6
        TextField {
            id: number
            Layout.preferredWidth: App.mobile ? 90 : 60
            text: panel.editor.freePageNumber()
            maximumLength: 3
            selectByMouse: true
            inputMethodHints: Qt.ImhPreferNumbers | Qt.ImhNoPredictiveText
            onAccepted: add.clicked()
            Accessible.name: qsTr("Number of the new page")
        }
        Button {
            id: add
            Layout.fillWidth: true
            text: qsTr("Add page")
            onClicked: {
                if (panel.editor.addPage(number.text)) {
                    number.text = panel.editor.freePageNumber();
                    panel.picked();
                }
            }
        }
    }
    Button {
        Layout.fillWidth: true
        text: qsTr("Remove page %1").arg(panel.editor.page.number)
        onClicked: panel.editor.removePage()
    }
}
