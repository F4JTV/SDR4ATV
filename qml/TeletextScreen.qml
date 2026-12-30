import QtQuick
import QtQuick.Controls
import SDR4ATV.Backend

// The page as a television shows it, with the cursor: click and type, or
// draw blocks.
Item {
    id: screen

    readonly property var editor: App.teletext
    property alias showCodes: view.showCodes
    property alias reveal: view.reveal

    function takeKeyboard() {
        input.forceActiveFocus();
        if (App.mobile)
            Qt.inputMethod.show();
    }

    TeletextView {
        id: view
        anchors.fill: parent
        editor: App.teletext
    }

    // cursor
    Rectangle {
        id: cursor
        x: view.originX + screen.editor.column * view.cellWidth
        y: view.originY + screen.editor.row * view.cellHeight
        width: view.cellWidth
        height: view.cellHeight
        color: "transparent"
        border.width: Math.max(1, Math.round(view.cellWidth / 7))
        border.color: Theme.accent
        visible: !screen.editor.drawing

        SequentialAnimation on opacity {
            running: cursor.visible
            loops: Animation.Infinite
            PropertyAction { value: 1 }
            PauseAnimation { duration: 550 }
            PropertyAction { value: 0.35 }
            PauseAnimation { duration: 450 }
        }
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        preventStealing: true
        cursorShape: screen.editor.drawing ? Qt.CrossCursor : Qt.IBeamCursor

        function pixelX(x) {
            return Math.floor((x - view.originX) * 2 / view.cellWidth);
        }
        function pixelY(y) {
            return Math.floor((y - view.originY) * 3 / view.cellHeight);
        }
        onPressed: mouse => {
            if (screen.editor.drawing) {
                input.forceActiveFocus();
                screen.editor.beginStroke(pixelX(mouse.x), pixelY(mouse.y), mouse.button === Qt.RightButton || eraser);
            } else {
                screen.editor.setCursor(Math.floor(pixelY(mouse.y) / 3), Math.floor(pixelX(mouse.x) / 2));
                screen.takeKeyboard();
            }
        }
        onPositionChanged: mouse => {
            if (screen.editor.drawing)
                screen.editor.strokeTo(pixelX(mouse.x), pixelY(mouse.y));
            else
                screen.editor.setCursor(Math.floor(pixelY(mouse.y) / 3), Math.floor(pixelX(mouse.x) / 2));
        }
        readonly property bool eraser: screen.eraser
    }

    property bool eraser: false

    // The keyboard goes through an invisible text field, so that dead keys
    // and on-screen keyboards work. It always holds one character: when it
    // disappears, Backspace was used.
    TextInput {
        id: input

        readonly property string keep: "."

        width: 1
        height: 1
        opacity: 0
        focus: true
        text: keep
        inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhSensitiveData | Qt.ImhNoAutoUppercase

        onTextChanged: {
            if (text === keep)
                return;
            const typed = text.startsWith(keep) ? text.slice(keep.length) : text;
            if (text.length === 0)
                screen.editor.backspace();
            else
                screen.editor.type(typed);
            text = keep;
            cursorPosition = keep.length;
        }
        onCursorPositionChanged: {
            if (cursorPosition < keep.length)
                cursorPosition = text.length;
        }

        Keys.onPressed: event => {
            const e = screen.editor;
            const colours = {};
            colours[Qt.Key_F1] = 1;
            colours[Qt.Key_F2] = 2;
            colours[Qt.Key_F3] = 3;
            colours[Qt.Key_F4] = 4;
            colours[Qt.Key_F5] = 5;
            colours[Qt.Key_F6] = 6;
            colours[Qt.Key_F7] = 7;
            event.accepted = true;
            if (event.matches(StandardKey.Undo))
                e.undo();
            else if (event.matches(StandardKey.Redo) || (event.key === Qt.Key_Y && event.modifiers & Qt.ControlModifier))
                e.redo();
            else if (event.matches(StandardKey.Copy))
                e.copyText();
            else if (event.matches(StandardKey.Paste))
                e.pasteText();
            else if (event.key === Qt.Key_Left)
                e.moveCursor(0, -1);
            else if (event.key === Qt.Key_Right)
                e.moveCursor(0, 1);
            else if (event.key === Qt.Key_Up)
                e.moveCursor(-1, 0);
            else if (event.key === Qt.Key_Down)
                e.moveCursor(1, 0);
            else if (event.key === Qt.Key_Home)
                e.moveToEdge(false);
            else if (event.key === Qt.Key_End)
                e.moveToEdge(true);
            else if (event.key === Qt.Key_PageUp)
                e.current = e.current - 1;
            else if (event.key === Qt.Key_PageDown)
                e.current = e.current + 1;
            else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter)
                e.newLine();
            else if (event.key === Qt.Key_Backspace)
                e.backspace();
            else if (event.key === Qt.Key_Delete)
                e.deleteCharacter();
            else if (event.key === Qt.Key_Escape)
                e.open = false;
            else if (colours[event.key] !== undefined)
                e.insertCode(colours[event.key] + (event.modifiers & Qt.ShiftModifier ? 0x10 : 0));
            else
                event.accepted = false;
        }
    }
}
