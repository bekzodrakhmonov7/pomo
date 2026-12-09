import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQuick.Shapes

// The timer's view: the phase and what it is for, the time left inside its
// ring, and the three buttons.
ColumnLayout {
    id: view

    // The window the view is in (Main.qml): its colours for text and
    // surfaces, its margin, its bottom line, and whether the shortcuts are
    // over the view.
    required property var window

    // Whether this is the view that is up. One that is not is out of sight,
    // and its shortcuts do nothing.
    required property bool up
    visible: up

    // As far apart as the window keeps the view from what is under it.
    spacing: 18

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

    // The timer's shortcuts. A held key repeats forty times a second, which
    // would start and pause the timer or hop through phases, so only + and -
    // repeat.
    Shortcut { sequence: "Space"; context: Qt.ApplicationShortcut; enabled: view.up; autoRepeat: false; onActivated: backend.toggle() }
    Shortcut { sequence: "S"; context: Qt.ApplicationShortcut; enabled: view.up; autoRepeat: false; onActivated: backend.skip() }
    Shortcut { sequence: "R"; context: Qt.ApplicationShortcut; enabled: view.up; autoRepeat: false; onActivated: backend.reset() }
    Shortcut {
        sequence: "Shift+R"; context: Qt.ApplicationShortcut; enabled: view.up; autoRepeat: false
        onActivated: { backend.newCycle(); view.window.announce(qsTr("New cycle")) }
    }
    Shortcut { sequences: ["+", "="]; context: Qt.ApplicationShortcut; enabled: view.up; onActivated: backend.adjust(1) }
    Shortcut { sequence: "-"; context: Qt.ApplicationShortcut; enabled: view.up; onActivated: backend.adjust(-1) }
    // The arrows do the same, but not under the shortcuts: there they scroll.
    Shortcut { sequence: "Up"; context: Qt.ApplicationShortcut; enabled: view.up && !view.window.helpVisible; onActivated: backend.adjust(1) }
    Shortcut { sequence: "Down"; context: Qt.ApplicationShortcut; enabled: view.up && !view.window.helpVisible; onActivated: backend.adjust(-1) }
    // Marks the current task done; with none there is nothing to mark.
    Shortcut { sequence: "X"; context: Qt.ApplicationShortcut; enabled: view.up; autoRepeat: false; onActivated: backend.markDone(backend.taskId) }
    Shortcut { sequences: [StandardKey.Undo]; context: Qt.ApplicationShortcut; enabled: view.up; onActivated: backend.undo() }
    // StandardKey.Redo is Ctrl+Shift+Z here already; naming it twice made
    // the two tie, and a tie never fires.
    Shortcut { sequences: [StandardKey.Redo]; context: Qt.ApplicationShortcut; enabled: view.up; onActivated: backend.redo() }

    // The same keys with what each does, as the shortcuts list them.
    readonly property var keys: [
        ["Space", qsTr("Start or pause")],
        ["S", qsTr("Skip to the next phase")],
        ["R", qsTr("Restart this phase")],
        ["Shift+R", qsTr("Start the session count over")],
        ["+ / ↑", qsTr("One minute longer")],
        ["- / ↓", qsTr("One minute shorter")],
        ["X", qsTr("Mark the current task done")],
        ["Ctrl+Z", qsTr("Undo")],
        ["Ctrl+Shift+Z", qsTr("Redo")],
    ]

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
        color: view.window.ink(0.7)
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
                strokeColor: view.window.ink(0.1)
                strokeWidth: ringBox.stroke
                fillColor: "transparent"
                PathAngleArc {
                    centerX: ring.width / 2; centerY: ring.height / 2
                    radiusX: ring.r; radiusY: ring.r
                    startAngle: 0; sweepAngle: 360
                }
            }
            ShapePath {
                strokeColor: view.ringColor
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
                text: view.clock(backend.remaining)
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
                color: view.window.soft(0.75)
                font.pixelSize: 14
            }
            Label {
                Layout.alignment: Qt.AlignHCenter
                objectName: "done"
                text: qsTr("%n sessions done", "", backend.completed)
                visible: ringBox.size >= 220 && implicitWidth <= parent.room
                color: view.window.soft(0.65)
                font.pixelSize: 13
            }
        }

        // Off under the shortcuts, so the click that closes them
        // doesn't start the timer as well.
        TapHandler { enabled: !view.window.helpVisible; onTapped: backend.toggle() }
    }

    // Reset, the main button and Skip in a row; where a narrow tile
    // or a long language doesn't fit them, the main button takes a
    // row of its own above the other two.
    GridLayout {
        id: buttons
        Layout.alignment: Qt.AlignHCenter
        // Against the window, not the view: the view is never
        // narrower than this row, so it would always seem to fit.
        readonly property bool wide: resetButton.implicitWidth + skipButton.implicitWidth
            + Math.max(128, mainButton.implicitWidth) + 20 <= view.window.width - 2 * view.window.margin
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
}
