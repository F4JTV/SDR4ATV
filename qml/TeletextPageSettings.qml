import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

// Number, title and options of the current page.
ColumnLayout {
    id: form

    readonly property var editor: App.teletext
    readonly property var page: editor.page

    spacing: App.mobile ? 10 : 8

    component Field: TextField {
        required property string name
        property string shown: ""

        Layout.fillWidth: true
        text: shown
        selectByMouse: true
        onShownChanged: text = shown
        onEditingFinished: {
            form.editor.setValue(name, text);
            text = shown;
        }
    }

    Label {
        Layout.fillWidth: true
        visible: form.page.automatic || form.page.follows
        wrapMode: Text.Wrap
        color: Theme.textDim
        text: form.page.automatic
              ? qsTr("Automatic page: SDR4ATV writes it from the settings. Change it and it becomes yours.")
              : qsTr("Your page. The lines of SDR4ATV about the transmission still follow the settings: rename one to write it yourself.")
    }
    Button {
        Layout.fillWidth: true
        visible: form.page.canRestore
        text: qsTr("Back to the automatic page")
        onClicked: form.editor.restoreAutomatic()
    }

    FormGrid {
        FormLabel {
            text: qsTr("Page number")
        }
        Field {
            name: "number"
            shown: form.page.number
            maximumLength: 3
            inputMethodHints: Qt.ImhPreferNumbers | Qt.ImhNoPredictiveText
        }
        FormLabel {
            text: qsTr("Title in the index")
        }
        Field {
            name: "description"
            shown: form.page.description
            maximumLength: 34
        }
        FormLabel {
            text: qsTr("Characters")
        }
        ComboBox {
            Layout.fillWidth: true
            model: form.editor.charsets
            currentIndex: form.page.charset
            onActivated: index => {
                form.editor.setValue("charset", index);
                currentIndex = Qt.binding(() => form.page.charset);
            }
        }
    }

    CheckBox {
        Layout.fillWidth: App.mobile
        text: qsTr("Sent")
        checked: form.page.enabled
        onToggled: {
            form.editor.setValue("enabled", checked);
            checked = Qt.binding(() => form.page.enabled);
        }
    }
    CheckBox {
        Layout.fillWidth: App.mobile
        text: qsTr("Subtitles (over the picture)")
        checked: form.page.subtitle
        onToggled: {
            form.editor.setValue("subtitle", checked);
            checked = Qt.binding(() => form.page.subtitle);
        }
    }

    Label {
        Layout.topMargin: 6
        text: qsTr("Colour keys of the remote control")
        color: Theme.textDim
        font.pixelSize: Theme.smallSize
        font.bold: true
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: 6
        Repeater {
            model: ["#ff453a", "#30d158", "#ffd60a", "#32d7e8"]
            delegate: ColumnLayout {
                id: link

                required property int index
                required property string modelData

                spacing: 3
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 4
                    radius: 2
                    color: link.modelData
                }
                Field {
                    name: "link" + link.index
                    shown: form.page.links[link.index] ?? ""
                    implicitWidth: 40
                    maximumLength: 3
                    horizontalAlignment: Text.AlignHCenter
                    placeholderText: "—"
                    inputMethodHints: Qt.ImhPreferNumbers | Qt.ImhNoPredictiveText
                }
            }
        }
    }

    Label {
        Layout.topMargin: 6
        text: qsTr("Subpages")
        color: Theme.textDim
        font.pixelSize: Theme.smallSize
        font.bold: true
    }
    RowLayout {
        Layout.fillWidth: true
        visible: form.page.subpages > 1
        Label {
            Layout.fillWidth: true
            text: qsTr("Seconds on screen")
            color: Theme.textDim
        }
        SpinBox {
            from: 1
            to: 999
            editable: true
            value: form.page.cycleTime
            onValueModified: {
                form.editor.setValue("cycleTime", value);
                value = Qt.binding(() => form.page.cycleTime);
            }
        }
    }
    Button {
        Layout.fillWidth: true
        text: qsTr("Add a subpage")
        onClicked: form.editor.addSubpage()
    }
}
