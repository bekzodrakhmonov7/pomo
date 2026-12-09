import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQuick.Shapes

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

    // Breaks use a softer ring so the phase reads at a glance.
    readonly property color ringColor: backend.phase === 0
        ? theme.accent : Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.55)

    // mm:ss in the language's digits; reads translator.language so it
    // re-renders on a language switch.
    function clock(seconds) {
        translator.language
        const loc = Qt.locale()
        const m = Math.floor(seconds / 60), s = seconds % 60
        return m.toLocaleString(loc, 'f', 0) + ":" + (s < 10 ? loc.zeroDigit : "") + s.toLocaleString(loc, 'f', 0)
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
            anchors.margins: 28
            spacing: 18

            Label {
                Layout.alignment: Qt.AlignHCenter
                text: backend.phaseName
                font.pixelSize: 22
                font.weight: Font.DemiBold
                // The full accent on breaks too: the softer one is for the
                // ring, and is too faint to read as text.
                color: theme.accent
            }

            // What the sessions are for, when `pomo task` has said.
            Label {
                objectName: "task"
                visible: text !== ""
                Layout.fillWidth: true
                Layout.topMargin: -12
                horizontalAlignment: Text.AlignHCenter
                textFormat: Text.PlainText
                text: backend.task
                elide: Text.ElideRight
                font.pixelSize: 14
                color: win.ink(0.7)
            }

            Item {
                id: ringBox
                objectName: "ring"
                Layout.fillWidth: true
                Layout.fillHeight: true
                readonly property real size: Math.min(width, height)
                readonly property real stroke: Math.max(8, size * 0.045)

                Shape {
                    id: ring
                    // A ring too small to go around the time would cross it.
                    visible: ringBox.size >= 120
                    width: ringBox.size
                    height: ringBox.size
                    anchors.centerIn: parent
                    preferredRendererType: Shape.CurveRenderer
                    readonly property real r: (width - ringBox.stroke) / 2

                    ShapePath {
                        strokeColor: win.ink(0.1)
                        strokeWidth: ringBox.stroke
                        fillColor: "transparent"
                        PathAngleArc {
                            centerX: ring.width / 2; centerY: ring.height / 2
                            radiusX: ring.r; radiusY: ring.r
                            startAngle: 0; sweepAngle: 360
                        }
                    }
                    ShapePath {
                        strokeColor: win.ringColor
                        strokeWidth: ringBox.stroke
                        fillColor: "transparent"
                        capStyle: ShapePath.RoundCap
                        PathAngleArc {
                            centerX: ring.width / 2; centerY: ring.height / 2
                            radiusX: ring.r; radiusY: ring.r
                            startAngle: -90
                            // Mirrored languages fill counter-clockwise.
                            sweepAngle: (Qt.application.layoutDirection === Qt.RightToLeft ? -360 : 360)
                                        * Math.max(0.0001, backend.progress)
                        }
                    }
                }

                ColumnLayout {
                    anchors.centerIn: parent
                    spacing: 6
                    // What fits inside the ring: in a small tile the lines
                    // under the time go, before the ring crosses them out.
                    readonly property real room: ringBox.size - 2 * ringBox.stroke - 24

                    Label {
                        Layout.alignment: Qt.AlignHCenter
                        text: win.clock(backend.remaining)
                        font.pixelSize: Math.max(28, Math.round(ringBox.size * 0.2))
                        font.weight: Font.Light
                        font.features: { "tnum": 1 }
                        color: theme.foreground
                    }
                    Label {
                        Layout.alignment: Qt.AlignHCenter
                        text: { translator.language; return qsTr("Session %1 of %2")
                                .arg(backend.cyclePosition.toLocaleString(Qt.locale(), 'f', 0))
                                .arg(backend.cycleLength.toLocaleString(Qt.locale(), 'f', 0)) }
                        visible: ringBox.size >= 190 && implicitWidth <= parent.room
                        color: win.soft(0.75)
                        font.pixelSize: 14
                    }
                    Label {
                        Layout.alignment: Qt.AlignHCenter
                        objectName: "done"
                        text: qsTr("%n sessions done", "", backend.completed)
                        visible: ringBox.size >= 220 && implicitWidth <= parent.room
                        color: win.soft(0.65)
                        font.pixelSize: 13
                    }
                }

                // Off under the shortcuts, so the click that closes them
                // doesn't start the timer as well.
                TapHandler { enabled: !win.helpVisible; onTapped: backend.toggle() }
            }

            // Reset, the main button and Skip in a row; where a narrow tile
            // or a long language doesn't fit them, the main button takes a
            // row of its own above the other two.
            GridLayout {
                id: buttons
                Layout.alignment: Qt.AlignHCenter
                // Against the window, not the column: the column is never
                // narrower than this row, so it would always seem to fit.
                readonly property bool wide: resetButton.implicitWidth + skipButton.implicitWidth
                    + Math.max(128, mainButton.implicitWidth) + 20 <= win.width - 56
                columns: wide ? 3 : 2
                columnSpacing: 10
                rowSpacing: 6

                Button {
                    id: resetButton
                    objectName: "reset"
                    Layout.row: buttons.wide ? 0 : 1
                    Layout.column: 0
                    Layout.alignment: Qt.AlignRight
                    text: qsTr("Reset")
                    flat: true
                    // Not inherited from the window, so said again here.
                    Material.roundedScale: theme.radius
                    focusPolicy: Qt.NoFocus
                    onClicked: backend.reset()
                }
                Button {
                    text: backend.running ? qsTr("Pause")
                        : backend.progress > 0 ? qsTr("Resume") : qsTr("Start")
                    id: mainButton
                    objectName: "main"
                    Layout.row: 0
                    Layout.column: buttons.wide ? 1 : 0
                    Layout.columnSpan: buttons.wide ? 1 : 2
                    Layout.alignment: Qt.AlignHCenter
                    focusPolicy: Qt.NoFocus
                    Layout.minimumWidth: 128
                    onClicked: backend.toggle()
                    // Drawn by hand so it is always the accent, whatever the
                    // Material variant does with highlighted buttons.
                    background: Rectangle {
                        implicitHeight: 44
                        radius: Math.min(22, theme.radius)
                        color: mainButton.down ? Qt.darker(theme.accent, 1.2)
                             : mainButton.hovered ? Qt.lighter(theme.accent, 1.08) : theme.accent
                    }
                    contentItem: Label {
                        text: mainButton.text
                        color: theme.accentForeground
                        font.weight: Font.DemiBold
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                }
                Button {
                    id: skipButton
                    objectName: "skip"
                    Layout.row: buttons.wide ? 0 : 1
                    Layout.column: buttons.wide ? 2 : 1
                    Layout.alignment: Qt.AlignLeft
                    text: qsTr("Skip")
                    flat: true
                    // Not inherited from the window, so said again here.
                    Material.roundedScale: theme.radius
                    focusPolicy: Qt.NoFocus
                    onClicked: backend.skip()
                }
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
