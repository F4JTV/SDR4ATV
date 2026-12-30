import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SDR4ATV.Backend

// Slider bound to a level setting, in dB or in steps, with its value and, on
// phones, exact - / + keys.
RowLayout {
    id: row

    required property string key
    property alias from: slider.from
    property alias to: slider.to
    property alias stepSize: slider.stepSize
    property real keyStep: 1
    property int decimals: 0
    property bool steps: false

    function change(value) {
        App.settings[key] = Math.min(to, Math.max(from, value));
    }

    Layout.fillWidth: true

    StepButton {
        text: "−"
        onClicked: row.change(slider.value - row.keyStep)
    }
    Slider {
        id: slider
        Layout.fillWidth: true
        value: App.settings[row.key]
        onMoved: row.change(value)
    }
    Label {
        Layout.preferredWidth: App.mobile ? (row.decimals > 1 ? 96 : 76) : row.decimals > 1 ? 66 : 52
        horizontalAlignment: Text.AlignRight
        font.family: Theme.monoFamily
        text: row.steps ? slider.value + " / " + slider.to : qsTr("%1 dB").arg(slider.value.toFixed(row.decimals))
    }
    StepButton {
        text: "+"
        onClicked: row.change(slider.value + row.keyStep)
    }
}
