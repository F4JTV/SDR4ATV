import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

// Spectrum and waterfall: a click tunes the receiver.
Card {
    id: card

    readonly property var s: Rx.stats
    readonly property real span: s.sampleRate ?? 0
    // converter with its oscillator above the signal: the spectrum is reversed
    readonly property bool reversed: App.settings.rxFreqMHz < App.settings.rxLoMHz

    title: qsTr("Spectrum")
    headerItems: [
        Label {
            visible: Rx.running && card.span > 0 && !App.mobile
            color: Theme.textFaint
            font.pixelSize: Theme.smallSize
            text: qsTr("%1 MHz shown, click a signal to receive it").arg(Number(card.span / 1e6).toFixed(card.span < 1e7 ? 2 : 1))
        }
    ]

    RxSpectrumView {
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.minimumHeight: App.mobile ? 260 : 150
        values: Rx.spectrum
        centreHz: card.s.centreHz ?? 0
        spanHz: Rx.running ? card.span : 0
        signalHz: card.s.signalHz ?? 0
        offsetHz: (card.reversed ? -1 : 1) * (card.s.offsetHz ?? 0) + (card.s.middleHz ?? 0)
        occupiedHz: card.s.carrier ? (card.s.occupiedHz ?? 0) : 0
        locked: Rx.receiving
        carriers: Rx.carriers
        oscillatorHz: App.settings.rxLoMHz * 1e6
        below: card.reversed
        traceColor: Theme.accent
        gridColor: Theme.panelBorder
        textColor: Theme.textDim
        markColor: Theme.warning
        goodColor: Theme.good
        onClicked: hz => Rx.tuneToRadio(hz)
    }
}
