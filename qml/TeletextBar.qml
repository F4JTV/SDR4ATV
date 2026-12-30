import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

// The teletext keys of a remote control
GridLayout {
    id: bar

    readonly property var reader: Rx.teletext

    // one line where it fits, else two
    readonly property bool narrow: width < pages.implicitWidth + 258 + choices.implicitWidth + 3 * columnSpacing
                                           + (subpages.visible ? subpages.implicitWidth : 0)

    columns: App.mobile ? 1 : narrow ? 2 : 4
    columnSpacing: 14
    rowSpacing: 8

    component Key: TeletextKey {
        Layout.fillWidth: App.mobile
        implicitWidth: Math.max(implicitContentWidth + leftPadding + rightPadding, App.mobile ? 44 : 32)
    }

    RowLayout {
        id: pages
        spacing: 6
        Key {
            text: "−"
            tip: qsTr("Previous page")
            onClicked: bar.reader.step(-1)
        }
        TextField {
            id: number
            Layout.preferredWidth: App.mobile ? 72 : 56
            horizontalAlignment: TextInput.AlignHCenter
            inputMethodHints: Qt.ImhDigitsOnly
            maximumLength: 3
            validator: RegularExpressionValidator {
                regularExpression: /[1-8][0-9]{0,2}/
            }
            text: bar.reader.number
            Accessible.name: qsTr("Page")
            onActiveFocusChanged: if (activeFocus) selectAll()
            onTextEdited: {
                if (text.length === 3) {
                    bar.reader.openPage(text);
                    selectAll();
                }
            }
            onEditingFinished: text = Qt.binding(() => bar.reader.number)
        }
        Key {
            text: "+"
            tip: qsTr("Next page")
            onClicked: bar.reader.step(1)
        }
        Key {
            text: qsTr("Index")
            tip: qsTr("First page of the service")
            onClicked: bar.reader.index()
        }
    }
    RowLayout { // Fastext
        Layout.fillWidth: true
        Layout.maximumWidth: App.mobile ? Number.POSITIVE_INFINITY : 420
        spacing: 6
        Repeater {
            model: ["#f0524a", "#3fb950", "#f5d742", "#35c9de"]
            delegate: Button {
                id: colour
                required property int index
                required property string modelData
                readonly property string target: bar.reader.links[index] ?? ""

                Layout.fillWidth: true
                Layout.preferredWidth: 60
                focusPolicy: Qt.NoFocus
                enabled: target !== ""
                text: target || "–"
                palette.buttonText: enabled ? "#101010" : Theme.textFaint
                background: Rectangle {
                    implicitHeight: 24
                    radius: 3
                    color: !colour.enabled ? Theme.field : colour.down ? Qt.darker(colour.modelData, 1.3) : colour.modelData
                    border.color: colour.enabled ? "transparent" : Qt.darker(colour.modelData, 1.8)
                }
                onClicked: bar.reader.openPage(target)
            }
        }
    }
    RowLayout {
        id: subpages
        readonly property bool several: bar.reader.subpageCount > 1

        visible: several || bar.reader.hidden
        spacing: 6
        Key {
            visible: subpages.several
            text: "‹"
            tip: qsTr("Previous subpage")
            onClicked: bar.reader.stepSubpage(-1)
        }
        Key {
            visible: subpages.several
            text: (bar.reader.subpage + 1) + "/" + bar.reader.subpageCount
            tip: bar.reader.held ? qsTr("Click to follow the subpages again") : qsTr("The subpages follow one another")
            checked: bar.reader.held
            onClicked: bar.reader.follow()
        }
        Key {
            visible: subpages.several
            text: "›"
            tip: qsTr("Next subpage")
            onClicked: bar.reader.stepSubpage(1)
        }
        Key {
            visible: bar.reader.hidden
            text: qsTr("Reveal")
            tip: qsTr("Show the concealed text")
            checkable: true
            checked: bar.reader.reveal
            onToggled: bar.reader.reveal = checked
        }
    }
    KeyRow {
        id: choices
        Layout.fillWidth: App.mobile
        Repeater {
            model: bar.reader.subtitles
            delegate: Key {
                required property string modelData
                text: qsTr("Subtitles %1").arg(modelData)
                checked: bar.reader.number === modelData
                onClicked: bar.reader.openPage(modelData)
            }
        }
        Key {
            text: qsTr("Over the picture")
            checkable: true
            checked: bar.reader.mix
            onToggled: bar.reader.mix = checked
        }
        Label {
            Layout.fillWidth: true
            Layout.leftMargin: 4
            Layout.minimumWidth: implicitWidth
            horizontalAlignment: Text.AlignRight
            color: Theme.textDim
            font.pixelSize: Theme.smallSize
            text: qsTr("Pages: %1").arg(bar.reader.pageCount)
        }
    }
}
