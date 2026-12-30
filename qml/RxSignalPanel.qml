import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

// The stages of the lock, the quality of the signal and its parameters.
Card {
    id: panel

    readonly property var s: Rx.stats
    readonly property bool analogue: App.settings.rxMode === 4
    readonly property bool locked: s.frame === true
    readonly property real mer: s.mer ?? 0
    readonly property real margin: s.margin ?? 0
    // good above 2, fair above 0; analogue: from 36 and 22 dB on
    readonly property real level: analogue ? (mer - 22) / 7 : margin

    function widthText(hz) {
        return hz >= 999500 ? qsTr("%1 MHz").arg(hz / 1e6) : qsTr("%1 kHz").arg(hz / 1e3);
    }
    function rate(sps) {
        return sps >= 999500 ? qsTr("%1 MS/s").arg((sps / 1e6).toFixed(3)) : qsTr("%1 kS/s").arg((sps / 1e3).toFixed(1));
    }

    title: qsTr("Signal")

    GridLayout {
        Layout.fillWidth: true
        columns: Theme.stackedForms ? 3 : 6
        columnSpacing: 4
        rowSpacing: 4
        LockLamp {
            text: panel.analogue ? qsTr("Signal") : qsTr("Carrier")
            on: panel.s.carrier === true
        }
        LockLamp {
            text: panel.analogue ? qsTr("Lines") : qsTr("Timing")
            on: panel.s.timing === true
        }
        LockLamp {
            text: panel.analogue ? qsTr("Colour") : qsTr("Phase")
            on: panel.s.phase === true
        }
        LockLamp {
            text: panel.analogue ? qsTr("Picture") : qsTr("Frame")
            on: panel.s.frame === true
        }
        LockLamp {
            text: panel.analogue ? qsTr("Sound") : qsTr("FEC")
            on: panel.s.fec === true
        }
        LockLamp {
            text: panel.analogue ? qsTr("Teletext") : qsTr("TS")
            on: panel.analogue ? Rx.teletext.available : panel.s.stream === true
        }
    }

    GridLayout {
        id: figures
        Layout.fillWidth: true
        columns: App.mobile && width < 310 ? 1 : 2
        columnSpacing: 14
        rowSpacing: 10

        Rectangle {
            Layout.alignment: Qt.AlignHCenter
            // on a phone, smaller to leave room for the figures beside it
            Layout.preferredWidth: App.mobile && figures.columns === 2 ? Math.min(150, Math.round(figures.width * 0.36)) : 150
            Layout.preferredHeight: Layout.preferredWidth
            color: Theme.field
            radius: 4
            ConstellationView {
                anchors.fill: parent
                anchors.margins: 4
                points: Rx.points
                trace: panel.analogue
                pointColor: Theme.accent
                gridColor: Theme.panelBorder
            }
        }
        ColumnLayout {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignTop
            spacing: 4

            RowLayout {
                Layout.fillWidth: true
                Label {
                    text: panel.analogue ? qsTr("S/N", "signal to noise of the picture") : qsTr("MER")
                    color: Theme.textDim
                }
                Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignRight
                    text: panel.locked ? qsTr("%1 dB").arg(panel.mer.toFixed(1)) : "—"
                    font.family: Theme.monoFamily
                    font.pixelSize: 20
                    font.bold: true
                    color: !panel.locked ? Theme.textFaint : panel.level > 2 ? Theme.good : panel.level > 0 ? Theme.warning : Theme.onAir
                }
            }
            ValueRow {
                visible: !panel.analogue
                name: qsTr("Margin")
                value: panel.locked && panel.s.marginKnown ? qsTr("D %1 dB").arg(panel.margin.toFixed(1)) : "—"
                valueColor: !panel.locked ? Theme.text : panel.margin > 2 ? Theme.good : panel.margin > 0 ? Theme.warning : Theme.onAir
            }
            ValueRow {
                name: qsTr("Mode")
                value: panel.locked ? [panel.s.standard, panel.s.modulation].join(" ") : "—"
            }
            ValueRow {
                visible: panel.analogue
                name: qsTr("Sound carrier")
                value: panel.s.soundHz > 0 ? qsTr("%1 MHz").arg((panel.s.soundHz / 1e6).toFixed(1)) : "—"
            }
            ValueRow {
                readonly property bool terrestrial: App.settings.rxMode === 3

                visible: !panel.analogue
                name: terrestrial ? qsTr("Channel width") : qsTr("Symbol rate")
                value: !panel.s.carrier ? "—" : terrestrial ? panel.widthText(panel.s.widthHz ?? 0) : panel.rate(panel.s.symbolRate)
            }
            ValueRow {
                name: qsTr("Offset")
                value: panel.s.carrier ? qsTr("%1 kHz").arg((Math.round((panel.s.offsetHz ?? 0) / 100) / 10 + 0).toFixed(1)) : "—"
            }
            ValueRow {
                visible: !panel.analogue
                name: qsTr("Bitrate")
                value: panel.s.stream ? App.formatRate(panel.s.bitrate ?? 0) : "—"
            }
            ValueRow {
                visible: !panel.analogue
                name: qsTr("Errors")
                value: panel.locked ? qsTr("%1 of %2 blocks").arg(panel.s.blocksBad ?? 0).arg((panel.s.blocksGood ?? 0) + (panel.s.blocksBad ?? 0)) : "—"
                valueColor: (panel.s.blocksBad ?? 0) > 0 ? Theme.warning : Theme.text
            }
        }
    }
    Label {
        Layout.fillWidth: true
        visible: text.length > 0
        wrapMode: Text.Wrap
        color: Theme.textFaint
        font.pixelSize: Theme.smallSize
        text: [panel.locked ? panel.s.details : "", panel.s.note].filter(t => t).join("\n")
    }
    Label {
        Layout.fillWidth: true
        visible: text.length > 0
        wrapMode: Text.Wrap
        color: Theme.warning
        font.pixelSize: Theme.smallSize
        text: [panel.s.notice, panel.s.audioError,
               (panel.s.cuts ?? 0) > 2 ? qsTr("Signal cut %1 times: samples are missing, on the USB link of this radio or at the transmitter. Try another USB port, without a hub.").arg(panel.s.cuts) : "",
               (panel.s.dropped ?? 0) > 0 ? qsTr("Samples lost: reduce the span, or close other programs.") : ""].filter(t => t).join("\n")
    }
}
