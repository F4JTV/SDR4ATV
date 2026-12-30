import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

// Colours, effects and drawing tools of the editor.
ColumnLayout {
    id: tools

    readonly property var editor: App.teletext
    property bool eraser: false

    component Heading: Label {
        Layout.fillWidth: true
        Layout.topMargin: 6
        color: Theme.textDim
        font.pixelSize: Theme.smallSize
        font.bold: true
    }
    component Hint: Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        color: Theme.textFaint
        font.pixelSize: Theme.smallSize
    }

    spacing: App.mobile ? 8 : 6

    RowLayout {
        Layout.fillWidth: true
        spacing: 6
        TeletextKey {
            text: qsTr("Text")
            checkable: true
            checked: !tools.editor.drawing
            autoExclusive: true
            onClicked: tools.editor.drawing = false
        }
        TeletextKey {
            text: qsTr("Draw")
            checkable: true
            checked: tools.editor.drawing
            autoExclusive: true
            onClicked: tools.editor.drawing = true
        }
    }

    // ---- text
    ColumnLayout {
        visible: !tools.editor.drawing
        Layout.fillWidth: true
        spacing: tools.spacing

        Heading {
            text: qsTr("Text colour")
        }
        TeletextColours {
            onChosen: colour => tools.editor.insertCode(colour)
        }
        Heading {
            text: qsTr("Background colour, then choose the text colour")
        }
        TeletextColours {
            black: true
            onChosen: colour => tools.editor.insertCodes(colour === 0 ? [0x1C] : [colour, 0x1D])
        }
        Hint {
            text: qsTr("Each colour or effect takes one position, applies up to the end of the row and shows as a small mark here, as a space on the television.")
        }

        Heading {
            text: qsTr("Effects")
        }
        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: 6
            rowSpacing: 6

            TeletextKey {
                text: qsTr("Double height")
                tip: qsTr("The next row is hidden by the double height characters")
                onClicked: tools.editor.insertCode(0x0D)
            }
            TeletextKey {
                text: qsTr("Normal height")
                onClicked: tools.editor.insertCode(0x0C)
            }
            TeletextKey {
                text: qsTr("Flash")
                onClicked: tools.editor.insertCode(0x08)
            }
            TeletextKey {
                text: qsTr("Steady")
                onClicked: tools.editor.insertCode(0x09)
            }
            TeletextKey {
                text: qsTr("Start box")
                tip: qsTr("Subtitles and newsflashes: only what is inside a box is shown over the picture")
                onClicked: tools.editor.insertCodes([0x0B, 0x0B])
            }
            TeletextKey {
                text: qsTr("End box")
                onClicked: tools.editor.insertCodes([0x0A, 0x0A])
            }
            TeletextKey {
                text: qsTr("Conceal")
                tip: qsTr("Hidden until the Reveal key of the remote control is used; ends at the next colour")
                onClicked: tools.editor.insertCode(0x18)
            }
        }
    }

    // ---- drawing
    ColumnLayout {
        visible: tools.editor.drawing
        Layout.fillWidth: true
        spacing: tools.spacing

        Heading {
            text: qsTr("Block colour")
        }
        TeletextColours {
            current: tools.eraser ? -1 : tools.editor.drawColour
            onChosen: colour => {
                tools.eraser = false;
                tools.editor.drawColour = colour;
            }
        }
        TeletextKey {
            text: qsTr("Eraser")
            checkable: true
            checked: tools.eraser
            onClicked: tools.eraser = !tools.eraser
        }
        Hint {
            text: App.mobile ? qsTr("Draw on the page with a finger. Each change of colour uses one position on the left.")
                             : qsTr("Draw on the page with the mouse, erase with the right button. Each change of colour uses one position on the left.")
        }
        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: 6
            rowSpacing: 6
            TeletextKey {
                text: qsTr("Separated blocks")
                tip: qsTr("Written at the cursor: the blocks on its right are separated by thin lines")
                onClicked: tools.editor.insertCode(0x1A)
            }
            TeletextKey {
                text: qsTr("Joined blocks")
                onClicked: tools.editor.insertCode(0x19)
            }
        }
    }

    Heading {
        text: qsTr("Rows")
    }
    GridLayout {
        Layout.fillWidth: true
        columns: 2
        columnSpacing: 6
        rowSpacing: 6
        TeletextKey {
            text: qsTr("Insert a row")
            onClicked: tools.editor.insertRow()
        }
        TeletextKey {
            text: qsTr("Delete the row")
            onClicked: tools.editor.deleteRow()
        }
        TeletextKey {
            text: qsTr("Paste text")
            onClicked: tools.editor.pasteText()
        }
        TeletextKey {
            text: qsTr("Clear the page")
            onClicked: tools.editor.clearPage()
        }
    }
}
