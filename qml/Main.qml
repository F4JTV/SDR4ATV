import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

DarkWindow {
    id: window

    width: App.mobile ? 412 : 1480
    height: App.mobile ? 900 : 940
    minimumWidth: App.mobile ? 320 : 1180
    minimumHeight: App.mobile ? 480 : 720
    visible: true
    // Android: no status or navigation bar (swipe from an edge to show them)
    visibility: App.platformName === "android" ? Window.FullScreen : Window.AutomaticVisibility
    title: App.onAir ? qsTr("SDR4ATV — ON AIR") : qsTr("SDR4ATV")

    Binding {
        target: Theme
        property: "stackedForms"
        value: App.mobile && window.width < 600
    }

    header: Loader {
        sourceComponent: App.mobile ? mobileHeader : desktopHeader
    }

    Component {
        id: desktopHeader
        HeaderBar {}
    }
    Component {
        id: mobileHeader
        MobileHeader {}
    }

    Loader {
        anchors.fill: parent
        anchors.margins: App.mobile ? 0 : Theme.spacing
        sourceComponent: App.mobile ? mobileLayout : desktopLayout
    }

    Toast {}

    // Teletext editor, over everything else
    Loader {
        active: App.teletext.open
        sourceComponent: TeletextWindow {}
    }

    Component {
        id: desktopLayout
        ColumnLayout {
            spacing: Theme.spacing

            MainTabs {
                id: tabs
                Layout.fillWidth: true
            }
            ErrorBanner {}
            StackLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: tabs.currentIndex

                ReceiveTab {}
                TransmitTab {}
                SettingsTab {}
            }
        }
    }
    Component {
        id: mobileLayout
        MobileLayout {}
    }
}
