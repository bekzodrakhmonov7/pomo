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

    // Which view is up, "tasks", "timer" or "stats": the one the window
    // shows, and the one whose own shortcuts act. Opened with nothing under
    // way, a focus phase that hasn't begun, Pomo shows what there is to do;
    // anything else is a timer to carry on with. Opening is every time the
    // window comes up, also after it was closed over a running timer, and it
    // is never on the stats.
    property string view: "timer"
    onVisibleChanged: if (visible)
        view = backend.phase === 0 && !backend.running && backend.progress === 0 ? "tasks" : "timer"

    // The stats are shown from one of the other two views, and left for the
    // one they were shown from.
    property string underStats: "timer"
    function showStats() {
        underStats = view
        view = "stats"
    }
    function leaveStats() {
        view = underStats
    }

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
        // The issues in the task list are those of the last answer, for as
        // long as GitHub can't be asked for them.
        if (github.error !== "") notes.push(github.error)
        return notes
    }
    function announce(text) {
        flash = text
        flashTimer.restart()
    }
    Timer { id: flashTimer; interval: 2500; onTriggered: win.flash = "" }
    // What was done to a task is said once the timer says it was done,
    // whichever key or command asked for it.
    Connections {
        target: backend
        function onAnnounced(what) { win.announce(what) }
    }
    // A task that becomes the current task ends the moment early, or the
    // line would go on saying "No task" under it.
    readonly property string currentTask: backend.taskId
    onCurrentTaskChanged: if (currentTask !== "") flash = ""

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

    // A whole number in the language's digits. Reads translator.language, so
    // that what is written with it is written again on a language switch.
    function digits(number) {
        translator.language
        return number.toLocaleString(Qt.locale(), 'f', 0)
    }
    // A count of finished focus sessions with its word, and a time in hours
    // and minutes, as the views write them: "6 sessions", "2 h 30 min".
    function sessions(count) {
        translator.language
        return qsTr("%Ln sessions", "", count)
    }
    function span(minutes) {
        const h = Math.floor(minutes / 60), m = minutes % 60
        return h === 0 ? qsTr("%1 min").arg(digits(m))
            : m === 0 ? qsTr("%1 h").arg(digits(h)) : qsTr("%1 h %2 min").arg(digits(h)).arg(digits(m))
    }

    // Whether the name of a task is being typed. Every key is the name's
    // then: all of the window's shortcuts are off, but for Ctrl+Q.
    readonly property bool typing: taskList.typing

    // The window's own shortcuts, which act whichever view is up; a view
    // keeps its own. A held key repeats forty times a second, which would
    // flip the shortcuts or the alarm back and forth, so each acts once.
    Shortcut { sequences: ["?", "F1"]; context: Qt.ApplicationShortcut; enabled: !win.typing; autoRepeat: false; onActivated: win.helpVisible = !win.helpVisible }
    Shortcut { sequence: "Esc"; context: Qt.ApplicationShortcut; enabled: win.helpVisible; onActivated: win.helpVisible = false }
    // While the shortcuts are up the arrows are theirs, for a window too
    // small to show them all; a view's own arrows are off meanwhile.
    Shortcut { sequences: ["Up", "K"]; context: Qt.ApplicationShortcut; enabled: win.helpVisible; onActivated: helpRows.scroll(-1) }
    Shortcut { sequences: ["Down", "J"]; context: Qt.ApplicationShortcut; enabled: win.helpVisible; onActivated: helpRows.scroll(1) }
    // Q closes the window, which leaves a running timer going in the
    // background; Ctrl+Q quits Pomo whatever the timer is doing.
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; enabled: !win.typing; autoRepeat: false; onActivated: win.close() }
    Shortcut { sequence: "Ctrl+Q"; context: Qt.ApplicationShortcut; autoRepeat: false; onActivated: Qt.quit() }
    // T goes between the task list and the timer. Over the stats it leaves
    // them and does what it would have done in the view they were shown from.
    Shortcut {
        sequence: "T"; context: Qt.ApplicationShortcut; enabled: !win.typing; autoRepeat: false
        onActivated: win.view = (win.view === "stats" ? win.underStats : win.view) === "timer" ? "tasks" : "timer"
    }
    // G shows the stats, and from the stats goes back.
    Shortcut {
        sequence: "G"; context: Qt.ApplicationShortcut; enabled: !win.typing; autoRepeat: false
        onActivated: win.view === "stats" ? win.leaveStats() : win.showStats()
    }
    // The task stays in the task list; the focus sessions from here on are
    // added to no task.
    Shortcut {
        sequence: "N"; context: Qt.ApplicationShortcut; enabled: !win.typing; autoRepeat: false
        onActivated: { backend.task = ""; win.announce(qsTr("No task")) }
    }
    // Undo and redo are the window's, since what they take back and put
    // back is the timer's and the task list's alike, in one order. In a
    // name that is being typed they take back and put back what was typed.
    Shortcut { sequences: [StandardKey.Undo]; context: Qt.ApplicationShortcut; enabled: !win.typing; onActivated: backend.undo() }
    // StandardKey.Redo is Ctrl+Shift+Z here already; naming it twice made
    // the two tie, and a tie never fires.
    Shortcut { sequences: [StandardKey.Redo]; context: Qt.ApplicationShortcut; enabled: !win.typing; onActivated: backend.redo() }
    Shortcut {
        sequence: "M"; context: Qt.ApplicationShortcut; enabled: !win.typing; autoRepeat: false
        onActivated: { alarm.toggle(); win.announce(alarm.enabled ? qsTr("Alarm on") : qsTr("Alarm off")) }
    }
    Shortcut {
        sequence: "D"; context: Qt.ApplicationShortcut; enabled: !win.typing; autoRepeat: false
        onActivated: {
            quiet.toggle()
            win.announce(quiet.enabled ? qsTr("Focus silences notifications") : qsTr("Focus leaves notifications on"))
        }
    }

    // The window's own keys and what each does, as the shortcuts list them.
    readonly property var keys: [
        ["T", qsTr("Show the tasks or the timer")],
        ["G", qsTr("Show or hide the stats")],
        ["N", qsTr("Clear the current task")],
        ["Ctrl+Z", qsTr("Undo")],
        ["Ctrl+Shift+Z", qsTr("Redo")],
        ["M", qsTr("Mute or unmute the alarm")],
        ["D", qsTr("Silence or allow notifications in focus")],
        ["?", qsTr("Show or hide shortcuts")],
        ["Q", qsTr("Close the window; a running timer keeps going")],
        ["Ctrl+Q", qsTr("Quit")],
    ]

    // What the shortcuts list, from the top: the keys of each view under the
    // view's name, the view that is up first and the others in the order
    // they have here, then the window's own. A heading is a row with no key.
    readonly property var shortcuts: {
        const views = [["tasks", qsTr("Tasks"), taskList.keys], ["timer", qsTr("Timer"), timer.keys],
                       ["stats", qsTr("Stats"), statsView.keys]]
        const sections = views.filter(([view]) => view === win.view)
            .concat(views.filter(([view]) => view !== win.view))
            .map(([view, heading, keys]) => [heading, keys])
        const rows = []
        for (const [heading, keys] of sections.concat([[qsTr("Everywhere"), win.keys]])) {
            rows.push({ row: rows.length, key: "", text: heading })
            for (const [key, text] of keys)
                rows.push({ row: rows.length, key: key, text: text })
        }
        return rows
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

            TaskListView {
                id: taskList
                Layout.fillWidth: true
                Layout.fillHeight: true
                window: win
                up: win.view === "tasks"
            }

            TimerView {
                id: timer
                Layout.fillWidth: true
                Layout.fillHeight: true
                window: win
                up: win.view === "timer"
            }

            StatsView {
                id: statsView
                Layout.fillWidth: true
                Layout.fillHeight: true
                window: win
                up: win.view === "stats"
            }

            Rectangle {
                Layout.fillWidth: true
                visible: win.trouble !== ""
                implicitHeight: errorLabel.implicitHeight + 16
                radius: Math.min(4, theme.radius)
                color: "#3a1d1d"
                Label {
                    id: errorLabel
                    objectName: "trouble"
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
                // What was just done is one line, cut short where the name
                // of a task is too long for it, so the views above keep
                // their room; the notes take the lines they need.
                maximumLineCount: win.flash !== "" ? 1 : 100
                elide: Text.ElideRight
                textFormat: Text.PlainText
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
            // Shown again, they start from the top.
            onVisibleChanged: helpRows.contentY = 0

            TapHandler { onTapped: win.helpVisible = false }

            // As tall as its rows where the window has the room for them, and
            // as tall as the window where it hasn't: there the rows scroll.
            Rectangle {
                id: helpBox
                anchors.centerIn: parent
                width: Math.min(parent.width - 32, helpGrid.implicitWidth + 48)
                height: Math.min(parent.height - 32, helpTitle.implicitHeight + helpColumn.spacing + helpGrid.implicitHeight + 40)
                radius: theme.radius
                color: theme.background
                border.color: win.ink(0.15)

                ColumnLayout {
                    id: helpColumn
                    anchors.fill: parent
                    anchors.margins: 20
                    spacing: 14

                    Label {
                        id: helpTitle
                        text: qsTr("Keyboard shortcuts")
                        font.pixelSize: 17
                        font.weight: Font.DemiBold
                    }

                    Flickable {
                        id: helpRows
                        objectName: "shortcuts"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        contentHeight: helpGrid.implicitHeight
                        boundsBehavior: Flickable.StopAtBounds
                        // Its bar is there whenever there is more than is in
                        // sight, in the box's margin and not over the rows.
                        ScrollBar.vertical: ScrollBar {
                            parent: helpBox
                            anchors.right: parent.right
                            anchors.rightMargin: 2
                            y: helpColumn.y + helpRows.y
                            height: helpRows.height
                            policy: helpRows.contentHeight > helpRows.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
                        }

                        function scroll(steps) {
                            contentY = Math.max(0, Math.min(contentHeight - height, contentY + steps * 48))
                        }

                        // What scrolls keeps the clicks on it to itself, so a
                        // click on the rows closes the shortcuts from here.
                        TapHandler { onTapped: win.helpVisible = false }

                        // Long descriptions wrap rather than run off a narrow window.
                        GridLayout {
                            id: helpGrid
                            width: helpRows.width
                            columns: 2
                            columnSpacing: 18
                            rowSpacing: 8

                            Repeater {
                                model: win.shortcuts.filter(row => row.key !== "")
                                delegate: Item {
                                    required property var modelData
                                    Layout.row: modelData.row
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
                                        objectName: "key"
                                        anchors.centerIn: parent
                                        text: modelData.key
                                        font.family: "monospace"
                                        font.pixelSize: 13
                                        color: theme.accent
                                    }
                                }
                            }
                            Repeater {
                                model: win.shortcuts
                                delegate: Label {
                                    required property var modelData
                                    readonly property bool heading: modelData.key === ""
                                    objectName: heading ? "heading" : "description"
                                    Layout.row: modelData.row
                                    Layout.column: heading ? 0 : 1
                                    Layout.columnSpan: heading ? 2 : 1
                                    Layout.topMargin: heading && modelData.row > 0 ? 8 : 0
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    text: modelData.text
                                    color: heading ? win.soft(0.65) : win.ink(0.85)
                                    font.pixelSize: heading ? 12 : 14
                                    font.capitalization: heading ? Font.AllUppercase : Font.MixedCase
                                    font.letterSpacing: heading ? 1 : 0
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
