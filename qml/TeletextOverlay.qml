import QtQuick
import QtQuick.Controls
import SDR4ATV.Backend

// The received teletext page over the picture. Keyboard: digits, arrows,
// Escape; a click on a page number opens it.
FocusScope {
    id: overlay

    readonly property var reader: Rx.teletext

    visible: reader.open
    focus: visible
    onVisibleChanged: if (visible) forceActiveFocus()

    TeletextReaderView {
        id: view
        anchors.fill: parent
        reader: overlay.reader
    }
    Label {
        anchors.centerIn: parent
        width: parent.width - 60
        visible: overlay.reader.waiting
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        font.pixelSize: 18
        style: Text.Outline
        styleColor: "black"
        text: overlay.reader.available ? qsTr("Waiting for page %1…").arg(overlay.reader.number)
                                       : qsTr("No teletext in this transmission")
    }
    MouseArea {
        anchors.fill: parent
        hoverEnabled: !App.mobile
        cursorShape: hoverEnabled && pageAt(mouseX, mouseY) ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: mouse => {
            overlay.forceActiveFocus();
            const page = pageAt(mouse.x, mouse.y);
            if (page)
                overlay.reader.openPage(page);
        }

        function pageAt(x, y) {
            return overlay.reader.numberAt(Math.floor((y - view.originY) / view.cellHeight),
                                           Math.floor((x - view.originX) / view.cellWidth));
        }
    }
    Keys.onPressed: event => {
        // the digit keys of a French keyboard, without the shift key
        const french = event.text.length === 1 ? "à&é\"'(-è_ç".indexOf(event.text) : -1;
        event.accepted = true;
        if (event.key >= Qt.Key_0 && event.key <= Qt.Key_9)
            reader.digit(event.key - Qt.Key_0);
        else if (french >= 0)
            reader.digit(french);
        else if (event.key === Qt.Key_Up || event.key === Qt.Key_PageUp)
            reader.step(1);
        else if (event.key === Qt.Key_Down || event.key === Qt.Key_PageDown)
            reader.step(-1);
        else if (event.key === Qt.Key_Left)
            reader.stepSubpage(-1);
        else if (event.key === Qt.Key_Right)
            reader.stepSubpage(1);
        else if (event.key === Qt.Key_Escape || event.key === Qt.Key_Back || event.key === Qt.Key_Back)
            reader.open = false;
        else
            event.accepted = false;
    }
}
