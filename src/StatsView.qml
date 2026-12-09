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
    // surfaces, its words for numbers and times, the view it goes back to,
    // and whether the shortcuts are over it.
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

    // What the view is, and which days it is of.
    ColumnLayout {
        Layout.alignment: Qt.AlignHCenter
        spacing: 2

        Label {
            Layout.alignment: Qt.AlignHCenter
            text: qsTr("Stats")
            font.pixelSize: 22
            font.weight: Font.DemiBold
            color: theme.accent
        }
        Label {
            objectName: "period"
            Layout.alignment: Qt.AlignHCenter
            text: qsTr("Last %1 days").arg(view.window.digits(7))
            font.pixelSize: 13
            color: view.window.soft(0.65)
        }
    }

    // The total: the finished focus sessions of those days, as the time
    // they add up to and as their number.
    ColumnLayout {
        Layout.alignment: Qt.AlignHCenter
        spacing: 2

        Label {
            objectName: "total"
            Layout.alignment: Qt.AlignHCenter
            text: view.window.span(stats.minutes)
            font.pixelSize: 34
            font.weight: Font.Light
            font.features: { "tnum": 1 }
            color: theme.foreground
        }
        Label {
            objectName: "count"
            Layout.alignment: Qt.AlignHCenter
            text: view.window.sessions(stats.sessions)
            font.pixelSize: 14
            color: view.window.soft(0.75)
        }
    }

    Item {
        Layout.fillWidth: true
        Layout.fillHeight: true
    }
}
