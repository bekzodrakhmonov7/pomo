import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 460
    height: 600
    minimumWidth: 360
    minimumHeight: 480
    visible: true
    title: "Pomo"
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.foreground: theme.foreground
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    property bool helpVisible: false

    // The room the window leaves around what is in it.
    readonly property int margin: 28

    // The bottom line: what was just switched, for a moment; otherwise what
    // Pomo is doing to the desktop and what is switched off; and the hint
    // when there is nothing to say.
    property string flash: ""
    readonly property var notes: {
        const notes = []
        if (control.outdated) notes.push(qsTr("Pomo was updated. Press Ctrl+Q and open it again."))
        if (backend.waiting) notes.push(qsTr("Time's up. Press Space to start."))
        if (quiet.holding) notes.push(qsTr("Notifications silenced"))
        if (!alarm.enabled) notes.push(qsTr("Alarm off"))
        return notes
    }
    function announce(text) {
        flash = text
        flashTimer.restart()
    }
    Timer { id: flashTimer; interval: 2500; onTriggered: win.flash = "" }

    // Everything that went wrong, a line each.
    readonly property string trouble: [backend.error, quiet.error, alarm.error].filter(error => error !== "").join("\n")

    // A running timer outlives the window: Pomo keeps going in the background
    // and `pomo` or the bar brings the window back. A paused one just quits;
    // its state is saved either way.
    onClosing: if (!backend.running) Qt.quit()

    // Text and surfaces are the theme's foreground at lower strengths, so
    // they read on any background, light or dark.
    function ink(alpha) {
        return Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, alpha)
    }

    // The quieter lines of text: the foreground at this strength, or as much
    // stronger as the theme needs for them to stay readable (4.5 to 1).
    function soft(alpha) {
        function light(c) {
            function part(v) { return v <= 0.03928 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4) }
            return 0.2126 * part(c.r) + 0.7152 * part(c.g) + 0.0722 * part(c.b)
        }
        const f = theme.foreground, b = theme.background, under = light(b)
        for (let a = alpha; a < 1; a += 0.04) {
            const over = light(Qt.rgba(f.r * a + b.r * (1 - a), f.g * a + b.g * (1 - a), f.b * a + b.b * (1 - a), 1))
            if ((Math.max(over, under) + 0.05) / (Math.min(over, under) + 0.05) >= 4.5)
                return ink(a)
        }
        return ink(1)
    }

    // A held key repeats forty times a second, which would start and pause
    // the timer or hop through phases, so only + and - repeat.
    Shortcut { sequences: ["?", "F1"]; context: Qt.ApplicationShortcut; autoRepeat: false; onActivated: win.helpVisible = !win.helpVisible }
    Shortcut { sequence: "Esc"; context: Qt.ApplicationShortcut; enabled: win.helpVisible; onActivated: win.helpVisible = false }
    // Q closes the window, which leaves a running timer going in the
    // background; Ctrl+Q quits Pomo whatever the timer is doing.
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; autoRepeat: false; onActivated: win.close() }
    Shortcut { sequence: "Ctrl+Q"; context: Qt.ApplicationShortcut; autoRepeat: false; onActivated: Qt.quit() }
    Shortcut { sequence: "Space"; context: Qt.ApplicationShortcut; autoRepeat: false; onActivated: backend.toggle() }
    Shortcut { sequence: "S"; context: Qt.ApplicationShortcut; autoRepeat: false; onActivated: backend.skip() }
    Shortcut { sequence: "R"; context: Qt.ApplicationShortcut; autoRepeat: false; onActivated: backend.reset() }
    Shortcut {
        sequence: "Shift+R"; context: Qt.ApplicationShortcut; autoRepeat: false
        onActivated: { backend.newCycle(); win.announce(qsTr("New cycle")) }
    }
    Shortcut { sequences: ["+", "=", "Up"]; context: Qt.ApplicationShortcut; onActivated: backend.adjust(1) }
    Shortcut { sequences: ["-", "Down"]; context: Qt.ApplicationShortcut; onActivated: backend.adjust(-1) }
    Shortcut { sequences: [StandardKey.Undo]; context: Qt.ApplicationShortcut; onActivated: backend.undo() }
    // StandardKey.Redo is Ctrl+Shift+Z here already; naming it twice made
    // the two tie, and a tie never fires.
    Shortcut { sequences: [StandardKey.Redo]; context: Qt.ApplicationShortcut; onActivated: backend.redo() }
    Shortcut {
        sequence: "M"; context: Qt.ApplicationShortcut; autoRepeat: false
        onActivated: { alarm.toggle(); win.announce(alarm.enabled ? qsTr("Alarm on") : qsTr("Alarm off")) }
    }
    Shortcut {
        sequence: "D"; context: Qt.ApplicationShortcut; autoRepeat: false
        onActivated: {
            quiet.toggle()
            win.announce(quiet.enabled ? qsTr("Focus silences notifications") : qsTr("Focus leaves notifications on"))
        }
    }

    // Right-to-left languages mirror the window; the Translator sets the
    // application's layout direction.
    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: win.margin
            spacing: 18

            TimerView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                window: win
            }

            Rectangle {
                Layout.fillWidth: true
                visible: win.trouble !== ""
                implicitHeight: errorLabel.implicitHeight + 16
                radius: Math.min(4, theme.radius)
                color: "#3a1d1d"
                Label {
                    id: errorLabel
                    anchors.fill: parent
                    anchors.margins: 8
                    text: win.trouble
                    color: "#ffb4ab"
                    wrapMode: Text.WordWrap
                }
            }

            Label {
                objectName: "status"
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: win.flash !== "" ? win.flash
                    : win.notes.length > 0 ? win.notes.join(" · ") : qsTr("Press ? for shortcuts")
                color: win.soft(win.flash !== "" || win.notes.length > 0 ? 0.75 : 0.65)
                font.pixelSize: 12
            }
        }

        // Every shortcut, toggled with ?.
        Rectangle {
            anchors.fill: parent
            visible: win.helpVisible
            color: Qt.rgba(theme.background.r, theme.background.g, theme.background.b, 0.92)

            TapHandler { onTapped: win.helpVisible = false }

            Rectangle {
                anchors.centerIn: parent
                width: Math.min(parent.width - 32, helpGrid.implicitWidth + 48)
                height: helpColumn.implicitHeight + 40
                radius: theme.radius
                color: theme.background
                border.color: win.ink(0.15)

                ColumnLayout {
                    id: helpColumn
                    anchors.fill: parent
                    anchors.margins: 20
                    spacing: 14

                    Label {
                        text: qsTr("Keyboard shortcuts")
                        font.pixelSize: 17
                        font.weight: Font.DemiBold
                    }

                    // Long descriptions wrap rather than run off a narrow window.
                    GridLayout {
                        id: helpGrid
                        Layout.fillWidth: true
                        columns: 2
                        columnSpacing: 18
                        rowSpacing: 8

                        Repeater {
                            model: ["Space", "S", "R", "Shift+R", "+ / ↑", "- / ↓", "Ctrl+Z", "Ctrl+Shift+Z", "M", "D", "?", "Q", "Ctrl+Q"]
                            delegate: Item {
                                required property var modelData
                                required property int index
                                Layout.row: index
                                Layout.column: 0
                                implicitWidth: keyLabel.implicitWidth + 14
                                implicitHeight: keyLabel.implicitHeight + 6
                                Rectangle {
                                    anchors.fill: parent
                                    radius: Math.min(4, theme.radius)
                                    color: win.ink(0.08)
                                }
                                Label {
                                    id: keyLabel
                                    anchors.centerIn: parent
                                    text: modelData
                                    font.family: "monospace"
                                    font.pixelSize: 13
                                    color: theme.accent
                                }
                            }
                        }
                        Repeater {
                            model: [qsTr("Start or pause"), qsTr("Skip to the next phase"), qsTr("Restart this phase"), qsTr("Start the session count over"),
                                    qsTr("One minute longer"), qsTr("One minute shorter"), qsTr("Undo"), qsTr("Redo"),
                                    qsTr("Mute or unmute the alarm"), qsTr("Silence or allow notifications in focus"),
                                    qsTr("Show or hide shortcuts"), qsTr("Close the window; a running timer keeps going"),
                                    qsTr("Quit")]
                            delegate: Label {
                                required property var modelData
                                required property int index
                                Layout.row: index
                                Layout.column: 1
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                text: modelData
                                color: win.ink(0.85)
                            }
                        }
                    }
                }
            }
        }
    }
}
