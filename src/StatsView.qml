import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The stats view: what the finished focus sessions of the last seven days
// add up to.
ColumnLayout {
    id: view
    objectName: "stats"

    // The window the view is in (Main.qml): its colours for text and
    // surfaces, the view it goes back to, and whether the shortcuts are over
    // it.
    required property var window

    // Whether this is the view that is up. One that is not is out of sight,
    // and its shortcuts do nothing.
    required property bool up
    visible: up

    // As far apart as the window keeps the view from what is under it.
    spacing: 18

    // The stats view's shortcuts. They are off while the shortcuts are over
    // the view: Esc closes those then.
    readonly property bool listening: up && !window.helpVisible
    Shortcut { sequence: "Esc"; context: Qt.ApplicationShortcut; enabled: view.listening; autoRepeat: false; onActivated: view.window.leaveStats() }

    Label {
        Layout.alignment: Qt.AlignHCenter
        text: qsTr("Stats")
        font.pixelSize: 22
        font.weight: Font.DemiBold
        color: theme.accent
    }

    Item {
        Layout.fillWidth: true
        Layout.fillHeight: true
    }
}
