import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The stats view: what the finished focus sessions of a period add up to,
// the last seven days, the last thirty or all time.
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

    // The cursor: the row it is on, a group's or a task's. Each time the
    // stats come up they are of the last seven days, whichever period was
    // chosen before, and added up anew, for the day it is by then; every
    // group is closed, and the cursor is on the first row, with the list at
    // its top.
    property int cursor: 0
    onUpChanged: if (up) {
        stats.closeAll()
        stats.period = 0
        stats.refresh()
        cursor = 0
        list.place = 0
        list.reveal()
    }
    onCursorChanged: list.reveal()

    // The stats order their rows themselves, and may do so under the cursor,
    // when a focus session finishes while they are up: the cursor is on a
    // group or a task, and goes where its row goes. That is noted before
    // the rows change and found again right after. One that has no session
    // any more, on a new day, leaves the cursor in its row, for the one that
    // comes up into it. The list notes its place at the same moment, and
    // settles there once the rows are made.
    property string cursorKey: ""
    Connections {
        target: stats
        function onModelAboutToBeReset() {
            view.cursorKey = stats.keyAt(view.cursor)
            list.place = list.contentY
        }
        function onModelReset() {
            const row = stats.rowOf(view.cursorKey)
            if (row >= 0)
                view.cursor = row
            Qt.callLater(list.settle)
        }
    }

    function move(rows) {
        cursor = Math.max(0, Math.min(list.count - 1, cursor + rows))
    }

    // Chooses a period, by its place among the three; a place past either
    // end is none, and changes nothing. Another period has other rows. The
    // cursor stays on its row where the period has that row too, as above,
    // and goes to the first row where it has not: what stood in the
    // cursor's row before says nothing about the row that is there now.
    // The groups that are open stay open.
    function choose(period) {
        const key = stats.keyAt(cursor)
        stats.period = period
        if (stats.rowOf(key) < 0)
            cursor = 0
    }

    // Opens the group in a row into its tasks, or closes it, and puts the
    // cursor on it. The rows of its tasks come in under it, or leave, and
    // the rows above stay where they are; the tasks that came in are
    // brought in sight.
    function openOrClose(row) {
        cursor = row
        const rows = list.count
        stats.openOrClose(row)
        if (list.count > rows)
            list.showOpened(row, list.count - rows)
    }

    // The stats view's shortcuts. They are off while the shortcuts are over
    // the view: the arrows scroll those then, and Esc closes them.
    readonly property bool listening: up && !window.helpVisible
    Shortcut { sequences: ["Up", "K"]; context: Qt.ApplicationShortcut; enabled: view.listening; onActivated: view.move(-1) }
    Shortcut { sequences: ["Down", "J"]; context: Qt.ApplicationShortcut; enabled: view.listening; onActivated: view.move(1) }
    // The period after the chosen one, and the one before it. At either end
    // there is none, and the key does nothing. A key chooses the period on
    // its own side: in a window read from the right the periods start on
    // the right, and there the one after is on the left.
    readonly property int rightwards: Qt.application.layoutDirection === Qt.RightToLeft ? -1 : 1
    Shortcut { sequences: ["Right", "L"]; context: Qt.ApplicationShortcut; enabled: view.listening; onActivated: view.choose(stats.period + view.rightwards) }
    Shortcut { sequences: ["Left", "H"]; context: Qt.ApplicationShortcut; enabled: view.listening; onActivated: view.choose(stats.period - view.rightwards) }
    Shortcut { sequence: "Esc"; context: Qt.ApplicationShortcut; enabled: view.listening; autoRepeat: false; onActivated: view.window.leaveStats() }
    // Opens the row under the cursor, or closes it. Held, it would open and
    // close it on and on, so it acts once.
    Shortcut {
        sequences: ["Return", "Enter"]; context: Qt.ApplicationShortcut; enabled: view.listening; autoRepeat: false
        onActivated: view.openOrClose(view.cursor)
    }

    // The same keys with what each does, as the shortcuts list them.
    readonly property var keys: [
        ["← → / H L", qsTr("Change the period")],
        ["↑ ↓ / K J", qsTr("Move the cursor")],
        ["Enter", qsTr("Open or close the row")],
        ["Esc", qsTr("Go back")],
    ]

    // What the view is, and the periods there are to see it for: the last
    // seven days, the last thirty, and all time. They stand side by side in
    // a track of their own, and the chosen one is marked: written as strong
    // as the total, on a ground that is raised from the track.
    ColumnLayout {
        Layout.alignment: Qt.AlignHCenter
        spacing: 6

        Label {
            objectName: "heading"
            Layout.alignment: Qt.AlignHCenter
            text: qsTr("Stats")
            font.pixelSize: 22
            font.weight: Font.DemiBold
            color: theme.accent
        }
        Rectangle {
            objectName: "periods"
            Layout.alignment: Qt.AlignHCenter
            implicitWidth: periods.implicitWidth + 4
            implicitHeight: periods.implicitHeight + 4
            radius: Math.min(height / 2, theme.radius + 2)
            color: view.window.ink(0.06)

            RowLayout {
                id: periods
                anchors.centerIn: parent
                spacing: 0

                Repeater {
                    model: stats.periods
                    delegate: Label {
                        id: period
                        objectName: "period"
                        required property int index
                        // The days of the period; all time has none.
                        required property int modelData
                        readonly property bool chosen: index === stats.period
                        // As tall as the tallest of the three, where the
                        // digits of a language stand taller than its words.
                        Layout.fillHeight: true
                        verticalAlignment: Text.AlignVCenter
                        textFormat: Text.PlainText
                        text: modelData > 0 ? qsTr("%1 days").arg(view.window.digits(modelData)) : qsTr("All time")
                        font.pixelSize: 13
                        color: chosen ? theme.foreground : view.window.soft(0.65)
                        leftPadding: 12
                        rightPadding: 12
                        topPadding: 4
                        bottomPadding: 4
                        background: Rectangle {
                            objectName: "chosen"
                            visible: period.chosen
                            radius: Math.min(height / 2, theme.radius)
                            color: view.window.ink(0.14)
                        }

                        // A click chooses the period. Off under the shortcuts,
                        // so the click that closes them doesn't choose the
                        // period under it as well.
                        TapHandler { enabled: !view.window.helpVisible; onTapped: view.choose(period.index) }
                    }
                }
            }
        }
    }

    // The total: the finished focus sessions of the chosen period, as the
    // time they add up to and as their number.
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

    // How much was focused from day to day: a bar for each day of the
    // period, the first day's first and today's last, as tall as the day's
    // minutes; for all time a bar for every seven days. The last seven days
    // have the day of the week under each bar and its time above it. The
    // others are too many for that: they have the dates at both ends, and
    // the time of the tallest bar over it.
    Item {
        id: chart
        objectName: "days"
        Layout.fillWidth: true
        implicitHeight: belowGround + small.height

        // The bars there is room for. All time can have more sevens than
        // can be told apart, at four pixels each: then it has the latest
        // of them, as many as there is room for, and its first date says
        // where they begin.
        readonly property int fit: Math.max(1, Math.floor(width / 4))
        readonly property var bars: stats.bars.length > fit ? stats.bars.slice(stats.bars.length - fit) : stats.bars
        // Whether each bar has words of its own: those of the last seven
        // days do.
        readonly property bool daily: stats.periods[stats.period] === 7
        // The most minutes a bar has, which the tallest stand for, and the
        // tallest bar, the latest of those as tall; -1 where no bar has any
        // minutes.
        readonly property int most: bars.reduce((most, bar) => Math.max(most, bar.minutes), 0)
        readonly property int tallest: {
            let tallest = -1
            for (let i = 0; i < bars.length; ++i) {
                if (most > 0 && bars[i].minutes === most)
                    tallest = i
            }
            return tallest
        }
        // Whether the first day and today are of different years, which
        // their dates then say.
        readonly property bool yearsDiffer: bars.length > 0 && bars[0].begins.slice(0, 4) !== bars[bars.length - 1].ends.slice(0, 4)
        // From the top: room for a time of two lines over the tallest bar,
        // the room the bars stand in, and the line they stand on, which
        // has the line of their days under it. The bars' room is a tenth
        // of the view's height, so a low window keeps more of its room for
        // the rows, within bounds.
        readonly property real room: Math.round(Math.max(32, Math.min(56, view.height / 10)))
        readonly property real ground: 2 * small.height + 3 + room
        // Where the words under that line begin: past the line, and a little
        // room under it.
        readonly property real belowGround: ground + 1 + 4
        // The room each bar has for its words, with some left between them.
        readonly property real slot: bars.length > 0 ? width / bars.length - 8 : 0
        // The format the days of the week are named in under the bars: as
        // the language shortens them, or by their narrowest name where one
        // of those is too wide for its room.
        readonly property int dayFormat: {
            translator.language
            for (let day = 0; day < 7; ++day) {
                if (small.advanceWidth(Qt.locale().dayName(day, Locale.ShortFormat)) > slot)
                    return Locale.NarrowFormat
            }
            return Locale.ShortFormat
        }

        // The words by the bars are written small, in the window's font.
        FontMetrics {
            id: small
            font.family: view.window.font.family
            font.pixelSize: 11
        }

        // Noon, where the window is, on a day as its bar has it,
        // "2026-03-10".
        function noonOf(iso) {
            const [year, month, day] = iso.split("-").map(Number)
            return new Date(year, month - 1, day, 12)
        }
        // A day as the language writes it in a long date, but with the
        // month's short name and without the day of the week, and without
        // the year where the ends are of one year: "Mar 21", "21. März",
        // "21 de mar". The long date's format is a run of parts: a letter
        // repeated, a word in quotes, or what stands between those.
        function date(iso) {
            translator.language
            const parts = Qt.locale().dateFormat(Locale.LongFormat).match(/'[^']*'|([A-Za-z])\1*|[^A-Za-z']+/g) || []
            const kept = []
            parts.forEach((part, i) => {
                if (/^d{1,2}$|^M{3,4}$/.test(part) || (chart.yearsDiffer && /^y+$/.test(part)))
                    kept.push(i)
            })
            const day = chart.noonOf(iso)
            if (kept.length < 2)
                return day.toLocaleDateString(Qt.locale(), Locale.ShortFormat)
            const format = parts.slice(Math.min(...kept), Math.max(...kept) + 1).join("")
            return day.toLocaleDateString(Qt.locale(), format.replace("MMMM", "MMM"))
        }
        // The time of a bar, in one line where it fits over the bar and in
        // two where it does not: the hours over the minutes.
        function time(minutes, width) {
            const whole = view.window.span(minutes)
            const hours = minutes - minutes % 60
            return small.advanceWidth(whole) <= width || hours === 0 || hours === minutes ? whole
                : view.window.span(hours) + "\n" + view.window.span(minutes - hours)
        }

        // The line the bars stand on.
        Rectangle {
            objectName: "axis"
            y: chart.ground
            width: parent.width
            height: 1
            color: view.window.ink(0.15)
        }
        // The first day of the bars and today, at the ends of that line,
        // where the bars have no words of their own.
        Label {
            objectName: "since"
            visible: text !== ""
            anchors.left: parent.left
            y: chart.belowGround
            textFormat: Text.PlainText
            text: !chart.daily && chart.bars.length > 0 ? chart.date(chart.bars[0].begins) : ""
            font.pixelSize: 11
            color: view.window.soft(0.65)
        }
        Label {
            objectName: "until"
            visible: text !== ""
            anchors.right: parent.right
            y: chart.belowGround
            textFormat: Text.PlainText
            text: !chart.daily && chart.bars.length > 0 ? chart.date(chart.bars[chart.bars.length - 1].ends) : ""
            font.pixelSize: 11
            color: view.window.soft(0.65)
        }

        Row {
            anchors.fill: parent

            Repeater {
                model: chart.bars
                delegate: Item {
                    id: day
                    objectName: "day"
                    required property int index
                    required property var modelData
                    width: chart.width / chart.bars.length
                    height: chart.height

                    Rectangle {
                        id: bar
                        objectName: "bar"
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: chart.ground - height
                        width: Math.max(1, Math.min(day.width * 0.6, 28))
                        height: chart.most > 0 ? chart.room * day.modelData.minutes / chart.most : 0
                        color: theme.accent
                    }
                    // Its time: of each day of the seven, in its own room,
                    // and of the tallest of the others, in one line that may
                    // stand over its neighbours, but never past the ends of
                    // the line the bars stand on.
                    Label {
                        objectName: "above"
                        visible: text !== ""
                        x: Math.max(-day.x, Math.min(chart.width - day.x - width, (day.width - width) / 2))
                        anchors.bottom: bar.top
                        anchors.bottomMargin: 3
                        horizontalAlignment: Text.AlignHCenter
                        textFormat: Text.PlainText
                        text: day.modelData.minutes === 0 ? ""
                            : chart.daily ? chart.time(day.modelData.minutes, chart.slot)
                            : day.index === chart.tallest ? view.window.span(day.modelData.minutes) : ""
                        font.pixelSize: 11
                        font.features: { "tnum": 1 }
                        lineHeight: 0.9
                        color: view.window.soft(0.65)
                    }
                    Label {
                        objectName: "under"
                        visible: text !== ""
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: chart.belowGround
                        textFormat: Text.PlainText
                        text: {
                            translator.language
                            return chart.daily ? Qt.locale().dayName(chart.noonOf(day.modelData.begins).getDay(),
                                                                     chart.dayFormat) : ""
                        }
                        font.pixelSize: 11
                        color: view.window.soft(0.65)
                    }
                }
            }
        }
    }

    // The widest a share is written: a hundred percent, in the language and
    // its digits. Every row keeps that room for its share, so the times
    // before the shares end in one line as well.
    TextMetrics {
        id: widestShare
        font.pixelSize: 12
        font.features: { "tnum": 1 }
        text: qsTr("%1%").arg(view.window.digits(100))
    }

    // What the focus went to: a row for each group, in the room that is
    // left.
    Item {
        Layout.fillWidth: true
        Layout.fillHeight: true

        ListView {
            id: list
            objectName: "groups"
            anchors.fill: parent
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            spacing: 2
            model: stats
            // Rows are made as they come into sight, none ahead of it, as
            // in the task list.
            cacheBuffer: 0

            // New stats have the rows made anew, and a list shows new rows
            // from the top. It is put back where it was, with the cursor's
            // row in sight: the row its group is in now or, when that group
            // has gone, the row the cursor was on, or the last one where
            // the list has become shorter than that.
            property real place: 0
            function settle() {
                view.cursor = Math.max(0, Math.min(view.cursor, count - 1))
                contentY = Math.max(0, Math.min(place, contentHeight - height))
                reveal()
            }

            // Brings the cursor's row in sight, moving the list no further
            // than that takes: a list longer than the window scrolls with
            // the cursor. A list that has no room yet has nothing in sight;
            // it does this once it has, and again in a window made smaller.
            // The rows are laid out first: asked for a row before it has
            // any, a list starts from that row instead of the top.
            //
            // Rows of two heights, a group's and a task's, leave the list
            // unsure of its length until the rows near the cursor's are
            // made, and the first move can stop short of the end: it is made
            // twice.
            function reveal() {
                if (height > 0)
                    bringInSight(view.cursor)
            }
            function bringInSight(row) {
                for (let twice = 0; twice < 2; ++twice) {
                    forceLayout()
                    positionViewAtIndex(row, ListView.Contain)
                }
            }
            onHeightChanged: reveal()

            // Brings the tasks of a row that has just opened in sight under
            // it, as many of them as there is room for with the row itself
            // in sight: a row opened low in the list would otherwise open
            // out of sight.
            function showOpened(row, tasks) {
                if (height > 0) {
                    bringInSight(row + tasks)
                    bringInSight(row)
                }
            }

            // A language read from the other side turns the list around,
            // which makes its rows anew.
            onEffectiveLayoutDirectionChanged: Qt.callLater(list.reveal)

            // A row is a group's or, under a group that is open, a task's.
            delegate: Item {
                id: row
                objectName: task ? "groupTask" : "group"
                required property int index
                required property string kind
                required property string name
                required property int minutes
                required property int share
                required property real length
                required property bool open
                readonly property bool task: kind === "task"
                width: ListView.view.width
                // A task's row is lower than a group's, with a slimmer bar:
                // the tasks of a group stand close under it.
                height: task ? 38 : 48

                Rectangle {
                    objectName: "cursor"
                    anchors.fill: parent
                    radius: theme.radius
                    color: view.window.ink(0.08)
                    visible: row.index === view.cursor
                }

                // A click does what Enter does, on the row clicked. Off
                // under the shortcuts, so the click that closes them
                // doesn't open the row under it as well.
                TapHandler { enabled: !view.window.helpVisible; onTapped: view.openOrClose(row.index) }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    anchors.topMargin: row.task ? 7 : 9
                    anchors.bottomMargin: row.task ? 7 : 9
                    spacing: row.task ? 5 : 6

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10

                        // What sets a task apart from the groups is its
                        // place: its name starts further in than its
                        // group's. Its time, its share and its bar stand
                        // where the groups' do, so they read as one column.
                        Item {
                            visible: row.task
                            implicitWidth: 6
                        }

                        // A repository goes by its owner and name, and a
                        // task by its own; the other two groups have the
                        // window's words for them. A name too long for the
                        // row is cut short, never wrapped, and starts on the
                        // left, which a mirrored window turns to the right.
                        Label {
                            objectName: "name"
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            text: row.kind === "repository" || row.task ? row.name
                                : row.kind === "localTasks" ? qsTr("Local tasks") : qsTr("No task")
                            horizontalAlignment: Text.AlignLeft
                            elide: Text.ElideRight
                            font.pixelSize: row.task ? 14 : 15
                            color: row.task ? view.window.soft(0.75) : view.window.ink(0.85)
                        }
                        Label {
                            objectName: "time"
                            textFormat: Text.PlainText
                            text: view.window.span(row.minutes)
                            font.pixelSize: 12
                            font.features: { "tnum": 1 }
                            color: view.window.soft(0.65)
                        }
                        Label {
                            objectName: "share"
                            Layout.preferredWidth: Math.max(implicitWidth, Math.ceil(widestShare.advanceWidth))
                            horizontalAlignment: Text.AlignRight
                            textFormat: Text.PlainText
                            text: qsTr("%1%").arg(view.window.digits(row.share))
                            font.pixelSize: 12
                            font.features: { "tnum": 1 }
                            color: view.window.soft(0.65)
                        }
                    }

                    // The bar in its track: as long as the group's minutes,
                    // the longest row's as long as the track.
                    Rectangle {
                        objectName: "track"
                        Layout.fillWidth: true
                        implicitHeight: row.task ? 4 : 6
                        radius: Math.min(height / 2, theme.radius)
                        color: view.window.ink(0.1)

                        Rectangle {
                            objectName: "bar"
                            anchors.left: parent.left
                            width: parent.width * row.length
                            height: parent.height
                            radius: parent.radius
                            color: theme.accent
                        }
                    }
                }
            }
        }

        // With no finished focus session in the chosen period there are no
        // rows, and this line is in their place, naming the period: the
        // first thing a new Pomo says of its stats.
        Label {
            objectName: "empty"
            // The days of the chosen period; all time has none.
            readonly property int days: stats.periods[stats.period]
            visible: stats.sessions === 0
            anchors.centerIn: parent
            width: Math.min(implicitWidth, parent.width)
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: days > 0 ? qsTr("No focus sessions finished in the last %1 days.").arg(view.window.digits(days))
                : qsTr("No focus sessions finished yet.")
            color: view.window.soft(0.65)
            font.pixelSize: 14
        }
    }
}
