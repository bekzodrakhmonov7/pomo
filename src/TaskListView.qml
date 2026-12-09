import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The task list's view: what there is to do, a row for each open task.
ColumnLayout {
    id: view

    // The window the view is in (Main.qml): its colours for text and
    // surfaces, the view it has up, and whether the shortcuts are over it.
    required property var window

    // Whether this is the view that is up. One that is not is out of sight,
    // and its shortcuts do nothing.
    required property bool up
    visible: up

    // As far apart as the window keeps the view from what is under it.
    spacing: 18

    // The cursor: the row Enter picks. Each time the task list comes up it
    // is on the current task, or on the first row when there is none, and
    // in sight wherever the list was left.
    property int cursor: 0
    onUpChanged: if (up) {
        cursor = Math.max(0, tasks.rowOf(backend.taskId))
        list.reveal()
    }
    onCursorChanged: list.reveal()

    // Whether the task list is in sight: its view is up, in a window that is
    // open. Each time it comes into sight GitHub is asked for the issues,
    // which join the rows when the answer comes; with that source off,
    // nothing is asked. Out of sight, Pomo asks for nothing.
    readonly property bool shown: up && window.visible
    onShownChanged: if (shown) github.refresh()

    // The task list orders its rows itself, and may do so under the cursor:
    // the cursor is on a task, and goes where the task's row goes. The task
    // is noted before the rows change and found again right after. One that
    // has left the task list leaves the cursor in its row, for the task that
    // comes up into it.
    property string cursorTask: ""
    Connections {
        target: tasks
        function onModelAboutToBeReset() { view.cursorTask = tasks.idAt(view.cursor) }
        function onModelReset() {
            const row = tasks.rowOf(view.cursorTask)
            if (row >= 0)
                view.cursor = row
        }
    }

    function move(rows) {
        cursor = Math.max(0, Math.min(tasks.count - 1, cursor + rows))
    }

    // Makes the task in a row the current task and shows the timer, which is
    // not started by it. A row that isn't there picks nothing.
    function pick(row) {
        const id = tasks.idAt(row)
        if (id === "")
            return
        backend.pickTask(id)
        view.window.view = "timer"
    }

    // Whether a name is being typed: the line under the list is open, and
    // has the keys. What is typed then is text, so the task list's shortcuts
    // are off for as long, and the window switches its own off as well.
    // Enter takes the name, and Esc gives up; a view that is no longer up
    // has given up too.
    property bool typing: false
    Connections {
        target: view
        function onUpChanged() { if (!view.up) view.typing = false }
    }

    // The task whose new name is being typed, by its id, so that it is still
    // that task when the rows change meanwhile; empty while the name is that
    // of a task to add.
    property string renaming: ""

    // Opens the line: empty for the name of a task to add, or holding the
    // name of the task to rename, to be changed there.
    function ask(id, name) {
        renaming = id
        line.text = name
        line.justOpened = true
        typing = true
    }

    // The task under the cursor is the one to rename, where it is Pomo's
    // own to change; one that isn't has no name to start from.
    function rename() {
        const id = tasks.idAt(cursor)
        const name = backend.nameToRename(id)
        if (name !== "")
            ask(id, name)
    }

    // Takes what the line holds: as a task to add, or as the new name. The
    // cursor goes to the task that has the name after that, wherever the
    // task list has its row; for a name an open task had already, that is
    // the task.
    function enter() {
        typing = false
        const id = renaming === "" ? backend.addTask(line.text) : backend.renameTask(renaming, line.text)
        const row = tasks.rowOf(id)
        if (row >= 0)
            cursor = row
    }

    // What a task has taken, as its row says it: its finished focus sessions
    // and their time, in the language's digits. A narrow window has the count
    // without its word, which leaves the task's name the larger part of the
    // row. Reads translator.language so it is written again on a language
    // switch.
    readonly property bool narrow: width < 360
    function taken(sessions, minutes) {
        translator.language
        const loc = Qt.locale()
        const digits = number => number.toLocaleString(loc, 'f', 0)
        const h = Math.floor(minutes / 60), m = minutes % 60
        const time = h === 0 ? qsTr("%1 min").arg(digits(m))
            : m === 0 ? qsTr("%1 h").arg(digits(h)) : qsTr("%1 h %2 min").arg(digits(h)).arg(digits(m))
        return (narrow ? digits(sessions) : qsTr("%Ln sessions", "", sessions)) + " · " + time
    }

    // The task list's shortcuts. They are off while the shortcuts are over
    // the view: the arrows scroll those then, and Esc closes them.
    readonly property bool listening: up && !window.helpVisible && !typing
    Shortcut { sequences: ["Up", "K"]; context: Qt.ApplicationShortcut; enabled: view.listening; onActivated: view.move(-1) }
    Shortcut { sequences: ["Down", "J"]; context: Qt.ApplicationShortcut; enabled: view.listening; onActivated: view.move(1) }
    Shortcut {
        sequences: ["Return", "Enter"]; context: Qt.ApplicationShortcut; enabled: view.listening; autoRepeat: false
        onActivated: view.pick(view.cursor)
    }
    // Esc held to give up a name is still down once the name is gone, and
    // would go on to leave the task list: it acts on the press alone.
    Shortcut { sequence: "Esc"; context: Qt.ApplicationShortcut; enabled: view.listening; autoRepeat: false; onActivated: view.window.view = "timer" }
    // Marks the task under the cursor done. A held key would go on to the
    // tasks after it, so it acts once.
    Shortcut {
        sequence: "X"; context: Qt.ApplicationShortcut; enabled: view.listening; autoRepeat: false
        onActivated: backend.markDone(tasks.idAt(view.cursor))
    }
    Shortcut { sequence: "A"; context: Qt.ApplicationShortcut; enabled: view.listening; autoRepeat: false; onActivated: view.ask("", "") }
    Shortcut { sequence: "E"; context: Qt.ApplicationShortcut; enabled: view.listening; autoRepeat: false; onActivated: view.rename() }
    // Takes the task under the cursor off the task list, and like X not the
    // tasks that come under the cursor while the key is held.
    Shortcut {
        sequence: "Delete"; context: Qt.ApplicationShortcut; enabled: view.listening; autoRepeat: false
        onActivated: backend.removeTask(tasks.idAt(view.cursor))
    }
    // Asks GitHub for the issues now, for one that was assigned a moment
    // ago; one answer is all a held key is after. With that source off, it
    // asks nothing.
    Shortcut { sequence: "F5"; context: Qt.ApplicationShortcut; enabled: view.listening; autoRepeat: false; onActivated: github.refresh() }

    // The same keys with what each does, as the shortcuts list them.
    readonly property var keys: [
        ["↑ ↓ / K J", qsTr("Move the cursor")],
        ["Enter", qsTr("Pick the task and show the timer")],
        ["Esc", qsTr("Show the timer")],
        ["X", qsTr("Mark the task done")],
        ["A", qsTr("Add a task")],
        ["E", qsTr("Rename the task")],
        ["Delete", qsTr("Remove the task")],
        ["F5", qsTr("Refresh the issues")],
    ]

    Label {
        Layout.alignment: Qt.AlignHCenter
        text: qsTr("Tasks")
        font.pixelSize: 22
        font.weight: Font.DemiBold
        color: theme.accent
    }

    Item {
        Layout.fillWidth: true
        Layout.fillHeight: true

        ListView {
            id: list
            objectName: "tasks"
            anchors.fill: parent
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            spacing: 2
            model: tasks
            // Rows are made as they come into sight, none ahead of it. One
            // still being made ahead when the list loses a row has Qt
            // complain about a row that is no longer there, and a list that
            // is not up takes its time making them.
            cacheBuffer: 0

            // A task that joins the task list, or leaves it, or a new order
            // has the rows made anew, and a list shows new rows from the top.
            // It is put back where it was, with the cursor's row in sight:
            // the row its task is in now or, when that task has left the
            // list, the row the cursor was on, or the last one where the list
            // has become shorter than that.
            property real place: 0

            // Brings the cursor's row in sight, moving the list no further
            // than that takes. A list that has no room yet has nothing in
            // sight; it does this once it has, and again in a window made
            // smaller. The rows are laid out first: asked for a row before
            // it has any, a list starts from that row instead of the top.
            function reveal() {
                if (height > 0) {
                    forceLayout()
                    positionViewAtIndex(view.cursor, ListView.Contain)
                }
            }
            onHeightChanged: reveal()
            function settle() {
                view.cursor = Math.max(0, Math.min(view.cursor, tasks.count - 1))
                contentY = Math.max(0, Math.min(place, contentHeight - height))
                reveal()
            }
            Connections {
                target: tasks
                function onModelAboutToBeReset() { list.place = list.contentY }
                function onModelReset() { Qt.callLater(list.settle) }
            }

            // A language read from the other side turns the list around,
            // which makes its rows anew as well.
            onEffectiveLayoutDirectionChanged: Qt.callLater(list.reveal)

            delegate: Item {
                id: row
                objectName: "row"
                required property int index
                required property string name
                required property string mark
                required property bool current
                required property int sessions
                required property int minutes
                width: ListView.view.width
                height: 40

                Rectangle {
                    objectName: "cursor"
                    anchors.fill: parent
                    radius: theme.radius
                    color: view.window.ink(0.08)
                    visible: row.index === view.cursor
                }

                // Off under the shortcuts, so the click that closes them
                // doesn't pick the task under it as well.
                TapHandler { enabled: !view.window.helpVisible; onTapped: view.pick(row.index) }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    spacing: 10

                    // The current task's mark. Its room is kept in every
                    // row, so the names start in one line.
                    Item {
                        implicitWidth: 8
                        implicitHeight: 8
                        Rectangle {
                            objectName: "current"
                            anchors.fill: parent
                            radius: width / 2
                            color: theme.accent
                            visible: row.current
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0

                        // A name too long for the row is cut short, never
                        // wrapped. It starts beside the mark whatever it is
                        // written in: on the left, which a mirrored window
                        // turns to the right.
                        Label {
                            objectName: "name"
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            text: row.name
                            horizontalAlignment: Text.AlignLeft
                            elide: Text.ElideRight
                            font.pixelSize: 15
                            font.weight: row.current ? Font.DemiBold : Font.Normal
                            color: row.current ? theme.accent : view.window.ink(0.85)
                        }

                        // Where an issue is, under its title: its repository
                        // and number, which are all that tells two issues of
                        // one title apart. A local task has no such line, and
                        // its name the middle of the row. Cut short, it is
                        // the number at the end that stays.
                        Label {
                            objectName: "mark"
                            Layout.fillWidth: true
                            visible: row.mark !== ""
                            textFormat: Text.PlainText
                            text: row.mark
                            horizontalAlignment: Text.AlignLeft
                            elide: Text.ElideLeft
                            font.pixelSize: 11
                            color: view.window.soft(0.65)
                        }
                    }

                    // What the task has taken: its finished focus sessions
                    // and their time. A task with none says nothing.
                    Label {
                        objectName: "sessions"
                        visible: row.sessions > 0
                        textFormat: Text.PlainText
                        text: view.taken(row.sessions, row.minutes)
                        font.pixelSize: 12
                        font.features: { "tnum": 1 }
                        color: view.window.soft(0.65)
                    }
                }
            }
        }

        Label {
            objectName: "empty"
            visible: tasks.count === 0
            anchors.centerIn: parent
            width: Math.min(implicitWidth, parent.width)
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: qsTr("No tasks yet. Press A to add one.")
            color: view.window.soft(0.65)
            font.pixelSize: 14
        }
    }

    // The line a task's name is typed into, there only while one is typed.
    // It has the keys for exactly as long: out of sight it would go on
    // taking them, and what was meant for the task list would be typed.
    TextField {
        id: line
        objectName: "line"
        Layout.fillWidth: true
        visible: view.typing
        focus: view.typing
        placeholderText: view.renaming === "" ? qsTr("Add a task") : qsTr("Rename the task")
        font.pixelSize: 15
        onAccepted: view.enter()
        Keys.onEscapePressed: view.typing = false

        // The key that opened the line may still be down, and a held key
        // repeats: what it repeats is no part of the name. The first key
        // pressed afresh is.
        property bool justOpened: false
        Keys.onPressed: event => {
            if (justOpened && event.isAutoRepeat)
                event.accepted = true
            else
                justOpened = false
        }
    }
}
