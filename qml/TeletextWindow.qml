import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

// Teletext editor over the whole window. Three columns on a computer; the
// page above the tools on a phone.
Popup {
    id: window

    readonly property var editor: App.teletext
    readonly property bool sent: App.running && (App.analog ? App.settings.anaTeletext
                                                            : App.settings.dvbTeletext && App.settings.sourceType !== 2 && App.teletextFits)

    parent: Overlay.overlay
    x: 0
    y: 0
    width: parent ? parent.width : 0
    height: parent ? parent.height : 0
    padding: 0
    modal: true
    focus: true
    closePolicy: Popup.NoAutoClose
    visible: true

    background: Rectangle {
        color: Theme.background
    }

    contentItem: Loader {
        sourceComponent: App.mobile ? phone : computer
    }

    component State: Label {
        elide: Text.ElideRight
        text: window.sent ? qsTr("ON AIR: each change is sent at once") : window.editor.message
        color: window.sent ? Theme.onAir : Theme.textDim
    }

    Component {
        id: computer

        ColumnLayout {
            spacing: 0

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: bar.implicitHeight + 20
                color: Theme.panel

                RowLayout {
                    id: bar
                    anchors.fill: parent
                    anchors.margins: 10
                    anchors.leftMargin: 16
                    spacing: 8

                    Label {
                        text: qsTr("Teletext pages")
                        font.pixelSize: 17
                        font.bold: true
                    }
                    State {
                        Layout.leftMargin: 14
                        Layout.fillWidth: true
                    }
                    TeletextKey {
                        Layout.fillWidth: false
                        text: qsTr("Undo")
                        enabled: window.editor.canUndo
                        onClicked: window.editor.undo()
                    }
                    TeletextKey {
                        Layout.fillWidth: false
                        text: qsTr("Redo")
                        enabled: window.editor.canRedo
                        onClicked: window.editor.redo()
                    }
                    TeletextFiles {
                        Layout.fillWidth: false
                        Layout.preferredWidth: 190
                        Layout.leftMargin: 10
                    }
                    Button {
                        Layout.leftMargin: 10
                        text: qsTr("Close")
                        highlighted: true
                        onClicked: window.editor.open = false
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.margins: 12
                spacing: 14

                TeletextPageList {
                    Layout.preferredWidth: 230
                    Layout.maximumWidth: 230
                    Layout.fillHeight: true
                    onPicked: page.takeKeyboard()
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 6

                    TeletextScreen {
                        id: page
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        showCodes: codes.checked
                        eraser: tools.eraser
                        Component.onCompleted: takeKeyboard()
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            color: Theme.textDim
                            text: window.sent && window.editor.message ? window.editor.message : window.editor.cursorInfo
                        }
                        CheckBox {
                            id: codes
                            focusPolicy: Qt.NoFocus
                            text: qsTr("Show the codes")
                            checked: true
                        }
                    }
                }

                ScrollView {
                    id: side
                    Layout.preferredWidth: 300
                    Layout.maximumWidth: 300
                    Layout.fillHeight: true
                    contentWidth: availableWidth
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                    ColumnLayout {
                        width: side.availableWidth
                        spacing: 10

                        TeletextTools {
                            id: tools
                            Layout.fillWidth: true
                            Layout.rightMargin: 12
                        }
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.rightMargin: 12
                            Layout.topMargin: 6
                            implicitHeight: 1
                            color: Theme.panelBorder
                        }
                        TeletextPageSettings {
                            Layout.fillWidth: true
                            Layout.rightMargin: 12
                        }
                        FormGrid {
                            Layout.rightMargin: 12
                            Layout.topMargin: 6
                            FormLabel {
                                text: qsTr("Header (all pages)")
                            }
                            SettingText {
                                key: "ttLabel"
                                maximumLength: 8
                                placeholderText: App.settings.serviceName
                            }
                        }
                    }
                }
            }
        }
    }

    Component {
        id: phone

        ColumnLayout {
            spacing: 0

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: phoneBar.implicitHeight + 16 + App.safeTop
                color: Theme.panel

                RowLayout {
                    id: phoneBar
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    anchors.margins: 8
                    anchors.leftMargin: App.safeLeft + 12
                    anchors.rightMargin: App.safeRight + 8
                    spacing: 8

                    Label {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        text: qsTr("Page %1").arg(window.editor.page.subpage > 0
                                                  ? window.editor.page.number + "/" + window.editor.page.subpage
                                                  : window.editor.page.number)
                        font.pixelSize: 19
                        font.bold: true
                    }
                    TeletextKey {
                        Layout.fillWidth: false
                        text: qsTr("Undo")
                        enabled: window.editor.canUndo
                        onClicked: window.editor.undo()
                    }
                    Button {
                        text: qsTr("Close")
                        onClicked: window.editor.open = false
                    }
                }
            }

            TeletextScreen {
                id: phonePage
                Layout.fillWidth: true
                Layout.leftMargin: App.safeLeft
                Layout.rightMargin: App.safeRight
                // 40 x 25 positions at the full width, within half the height
                Layout.preferredHeight: Math.min(Math.floor(window.width / 40) * 1.5 * 25, window.height * 0.5)
                eraser: phoneTools.eraser
            }
            Label {
                Layout.fillWidth: true
                Layout.margins: 6
                Layout.leftMargin: 12
                elide: Text.ElideRight
                color: window.sent && !window.editor.message ? Theme.onAir : Theme.textDim
                font.pixelSize: 13
                text: window.editor.message ? window.editor.message
                                            : window.sent ? qsTr("ON AIR: each change is sent at once") : window.editor.cursorInfo
            }

            // cursor keys: on-screen keyboards have none
            RowLayout {
                visible: phoneTabs.currentIndex === 0 && !window.editor.drawing
                Layout.fillWidth: true
                Layout.leftMargin: 10
                Layout.rightMargin: 10
                spacing: 6

                TeletextKey {
                    text: "←"
                    autoRepeat: true
                    onClicked: window.editor.moveCursor(0, -1)
                }
                TeletextKey {
                    text: "→"
                    autoRepeat: true
                    onClicked: window.editor.moveCursor(0, 1)
                }
                TeletextKey {
                    text: "↑"
                    autoRepeat: true
                    onClicked: window.editor.moveCursor(-1, 0)
                }
                TeletextKey {
                    text: "↓"
                    autoRepeat: true
                    onClicked: window.editor.moveCursor(1, 0)
                }
                TeletextKey {
                    text: "⌫"
                    autoRepeat: true
                    onClicked: window.editor.backspace()
                }
            }

            StackLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.margins: 10
                Layout.topMargin: 6
                currentIndex: phoneTabs.currentIndex

                PanelColumn {
                    TeletextTools {
                        id: phoneTools
                        Layout.fillWidth: true
                    }
                }
                TeletextPageList {
                    onPicked: phoneTabs.currentIndex = 0
                }
                PanelColumn {
                    TeletextPageSettings {
                        Layout.fillWidth: true
                    }
                    FormGrid {
                        FormLabel {
                            text: qsTr("Header (all pages)")
                        }
                        SettingText {
                            key: "ttLabel"
                            maximumLength: 8
                            placeholderText: App.settings.serviceName
                        }
                    }
                    TeletextFiles {
                        Layout.fillWidth: true
                        Layout.topMargin: 8
                    }
                }
            }

            TabBar {
                id: phoneTabs
                Layout.fillWidth: true
                Layout.margins: 6
                Layout.topMargin: 0

                TabButton {
                    implicitHeight: 52
                    text: qsTr("Edit")
                }
                TabButton {
                    implicitHeight: 52
                    text: qsTr("Pages")
                }
                TabButton {
                    implicitHeight: 52
                    text: qsTr("Settings")
                }
            }
        }
    }
}
