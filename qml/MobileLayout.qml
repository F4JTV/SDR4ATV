import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

// Phone / tablet layout: receive, transmit and settings with the tab bar at the
// bottom; the buttons stay visible in the header.
ColumnLayout {
    id: layout

    spacing: 0

    ErrorBanner {
        Layout.margins: Theme.spacing
        Layout.bottomMargin: 0
    }

    StackLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        currentIndex: tabs.currentIndex

        PanelColumn {
            id: receive
            padding: Theme.spacing
            VideoCard {
                // (with the phone on its side, the whole picture stays in view)
                implicitHeight: Math.round(Math.min(width * 9 / 16, receive.height - 2 * Theme.spacing)) + controlsHeight
            }
            RxSpectrumCard {}
            RxTuningPanel {}
            RxSignalPanel {}
            RxServicePanel {}
        }

        ColumnLayout {
            spacing: 0
            TabBar {
                id: steps

                component Step: TabButton {
                    implicitHeight: 46
                    font.pixelSize: 14
                }

                Layout.fillWidth: true
                Layout.margins: 6
                Component.onCompleted: currentIndex = App.settings.mobileTab
                onCurrentIndexChanged: App.settings.mobileTab = currentIndex

                Step {
                    text: qsTr("Source")
                }
                Step {
                    text: qsTr("Station")
                }
                Step {
                    text: qsTr("Mode")
                }
                Step {
                    text: qsTr("RF")
                }
                Step {
                    text: qsTr("Signal")
                }
            }
            StackLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.margins: Theme.spacing
                Layout.topMargin: 0
                currentIndex: steps.currentIndex

                PanelColumn {
                    SourcePanel {}
                    PreviewCard {}
                }
                PanelColumn {
                    ServicePanel {}
                    EncodingPanel {}
                    TeletextPanel {}
                }
                PanelColumn {
                    ModulationPanel {}
                }
                PanelColumn {
                    RfPanel {}
                }
                PanelColumn {
                    StatusPanel {}
                }
            }
        }

        PanelColumn {
            padding: Theme.spacing
            RxRadioPanel {}
            TxRadioPanel {}
            InterfacePanel {}
            AboutPanel {}
        }
    }

    MainTabs {
        id: tabs
        Layout.fillWidth: true
        Layout.margins: 6
        Layout.topMargin: 0
    }
}
