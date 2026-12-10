import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQuick.Shapes

// The stats view: what the finished focus sessions of a period add up to,
// the last seven days, the last thirty or all time. It is a page that
// scrolls as a whole: the total and how it compares with the period before,
// three figures, the focus day by day, the hours it was in, and what it
// went to, a row for each group.
Item {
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

    // The cursor: the row it is on, a group's or a task's. Each time the
    // stats come up they are of the last seven days, whichever period was
    // chosen before, and added up anew, for the day it is by then; every
    // group is closed, the cursor is on the first row, and the page is at
    // its top.
    property int cursor: 0
    onUpChanged: if (up) {
        stats.closeAll()
        stats.period = 0
        stats.refresh()
        cursor = 0
        hoveredBar = -1
        hoveredHour = -1
        place = 0
        following = false
        page.contentY = 0
    }

    // The stats order their rows themselves, and may do so under the cursor,
    // when a focus session finishes while they are up: the cursor is on a
    // group or a task, and goes where its row goes. That is noted before
    // the rows change and found again right after. One that has no session
    // any more, on a new day, leaves the cursor in its row, for the one that
    // comes up into it. The page notes where it was at the same moment, and
    // whether the cursor's row was in sight, and settles there once the
    // rows are made.
    property string cursorKey: ""
    property real place: 0
    property bool following: false
    Connections {
        target: stats
        function onModelAboutToBeReset() {
            view.cursorKey = stats.keyAt(view.cursor)
            view.place = page.contentY
            view.following = view.inSight(view.cursor)
        }
        function onModelReset() {
            const row = stats.rowOf(view.cursorKey)
            if (row >= 0)
                view.cursor = row
            Qt.callLater(view.settle)
        }
    }

    // New stats have the rows made anew, which the page may have scrolled
    // back for meanwhile. It is put back where it was: with the cursor's row
    // in sight where it was in sight before, the row its group is in now
    // or, when that group has gone, the row the cursor was on, or the last
    // one where there are fewer rows than that.
    function settle() {
        cursor = Math.max(0, Math.min(cursor, rowsRepeater.count - 1))
        rowsColumn.forceLayout()
        page.contentY = Math.max(0, Math.min(place, page.contentHeight - page.height))
        if (following)
            reveal()
    }

    // Moves the cursor over the rows, and the page with it. Up from the
    // first row goes to the top of the page, where the total and the charts
    // are.
    function move(rows) {
        if (rows < 0 && cursor === 0) {
            page.contentY = 0
            return
        }
        cursor = Math.max(0, Math.min(rowsRepeater.count - 1, cursor + rows))
        reveal()
    }

    // Chooses a period, by its place among the three; a place past either
    // end is none, and changes nothing. Another period has other rows. The
    // cursor stays on its row where the period has that row too, as above,
    // and goes to the first row where it has not: what stood in the
    // cursor's row before says nothing about the row that is there now.
    // The groups that are open stay open.
    function choose(period) {
        const key = stats.keyAt(cursor)
        hoveredBar = -1
        hoveredHour = -1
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
        const rows = rowsRepeater.count
        stats.openOrClose(row)
        if (rowsRepeater.count > rows)
            showOpened(row, rowsRepeater.count - rows)
        else
            reveal()
    }

    // Where a row is on the page, from its top: null for a row there isn't.
    function rowAt(row) {
        return row >= 0 && row < rowsRepeater.count ? rowsRepeater.itemAt(row) : null
    }
    function topOf(row) {
        return rowAt(row).mapToItem(content, 0, 0).y
    }
    // Whether a row is in sight on the page, neither above it nor below it.
    function inSight(row) {
        if (!rowAt(row) || page.height <= 0)
            return false
        const top = topOf(row)
        return top >= page.contentY - 0.5 && top + rowAt(row).height <= page.contentY + page.height + 0.5
    }
    // Brings a row in sight, moving the page no further than that takes. A
    // page that has no room yet has nothing in sight. The rows are laid out
    // first, as those that just came in are not yet.
    function bringInSight(row) {
        if (!rowAt(row) || page.height <= 0)
            return
        rowsColumn.forceLayout()
        const top = topOf(row), bottom = top + rowAt(row).height
        if (top < page.contentY)
            page.contentY = top
        else if (bottom > page.contentY + page.height)
            page.contentY = Math.max(0, bottom - page.height)
    }
    function reveal() {
        bringInSight(cursor)
    }
    // Brings the tasks of a row that has just opened in sight under it, as
    // many of them as there is room for with the row itself in sight: a row
    // opened low on the page would otherwise open out of sight.
    function showOpened(row, tasks) {
        bringInSight(row + tasks)
        bringInSight(row)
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
    readonly property bool mirrored: Qt.application.layoutDirection === Qt.RightToLeft
    readonly property int rightwards: mirrored ? -1 : 1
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

    // The days of the chosen period; all time has none.
    readonly property int days: stats.periods[stats.period]

    // A measure that grows with the window: this share of its width, but
    // never less than the least nor more than the most. The margins, the
    // total and the charts grow so, and a wide window has room to spare.
    function grow(least, share, most) {
        return Math.round(Math.max(least, Math.min(most, view.window.width * share)))
    }

    // A day as the language writes it in a long date, but with the month's
    // short name and without the day of the week or the year: "Mar 21",
    // "21. März", "21 de mar". With the day of the week where it is asked
    // for, "Saturday, Mar 21", and with the year where that is: "Mar 21,
    // 2025". The day is noon of it where the window is, as the stats hand
    // every day over. The long date's format is a run of parts: a letter
    // repeated, a word in quotes, or what stands between those.
    function dateOf(day, weekday, year) {
        translator.language
        const parts = Qt.locale().dateFormat(Locale.LongFormat).match(/'[^']*'|([A-Za-z])\1*|[^A-Za-z']+/g) || []
        const kept = []
        parts.forEach((part, i) => {
            if (/^d{1,2}$|^M{3,4}$/.test(part) || (weekday && /^d{4}$/.test(part)) || (year && /^y+$/.test(part)))
                kept.push(i)
        })
        if (kept.length < 2)
            return day.toLocaleDateString(Qt.locale(), Locale.ShortFormat)
        const format = parts.slice(Math.min(...kept), Math.max(...kept) + 1).join("")
        return day.toLocaleDateString(Qt.locale(), format.replace("MMMM", "MMM"))
    }
    // The hour of the clock a time of the day begins, as the language
    // writes a time: "9:00 AM", "09:00". The clock goes round past midnight.
    function clockTime(clock) {
        translator.language
        return new Date(2000, 0, 3, clock % 24, 0).toLocaleTimeString(Qt.locale(), Locale.ShortFormat)
    }
    // A line that starts with a day's name, as some languages write it
    // small, starts with a capital all the same.
    function capitalized(text) {
        return text.charAt(0).toLocaleUpperCase() + text.slice(1)
    }
    // The days of the week said of each of them, as the hours of thirty
    // days and of all time are: Sunday's first, as the language's dayName()
    // counts them.
    function everyDay(day) {
        translator.language
        return [qsTr("Sundays"), qsTr("Mondays"), qsTr("Tuesdays"), qsTr("Wednesdays"), qsTr("Thursdays"),
                qsTr("Fridays"), qsTr("Saturdays")][day]
    }

    // The bar of the chart and the hour of a day the pointer is over: what
    // the line over each chart then says, in place of what it says of the
    // whole period. -1 where it is over none.
    property int hoveredBar: -1
    property int hoveredHour: -1
    property int hoveredDay: -1

    // The words by the bars and the hours are written small, in the
    // window's font.
    FontMetrics {
        id: small
        font.family: view.window.font.family
        font.pixelSize: 11
    }

    // The page: everything the view shows, from the heading to the last
    // row. It reaches to the window's sides and top, so it scrolls past the
    // window's margins rather than inside them, with its bar at the
    // window's side.
    Flickable {
        id: page
        objectName: "page"
        anchors.fill: parent
        anchors.leftMargin: -view.window.margin
        anchors.rightMargin: -view.window.margin
        anchors.topMargin: -view.window.margin
        clip: true
        contentWidth: width
        contentHeight: content.height
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        // The page's room, between margins that grow with the window, and
        // no wider than lines are still read across. Where the room is wide
        // enough, the page is in two columns: the charts on one side and the
        // rows on the other, the charts' with more of the room.
        Item {
            id: content
            readonly property bool wide: width >= 520 + 64 + 400
            readonly property real first: wide ? 520 + (width - 984) * 1.4 / 2.4 : width
            readonly property real second: wide ? width - first - 64 : width
            width: Math.min(1440, page.width - 2 * view.grow(28, 0.04, 72))
            x: (page.width - width) / 2
            height: Math.max(charts.y + charts.height, groups.y + groups.height) + 10

            // What the view is, and the periods there are to see it for:
            // the last seven days, the last thirty, and all time. They stand
            // side by side in a track of their own, and the chosen one is
            // marked: written as strong as the total, on a ground that is
            // raised from the track.
            Column {
                id: header
                anchors.horizontalCenter: parent.horizontalCenter
                y: view.grow(28, 0.03, 56)
                spacing: 6

                Label {
                    objectName: "heading"
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: qsTr("Stats")
                    font.pixelSize: 22
                    font.weight: Font.DemiBold
                    color: theme.accent
                }
                Rectangle {
                    objectName: "periods"
                    anchors.horizontalCenter: parent.horizontalCenter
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
                                // As tall as the tallest of the three, where
                                // the digits of a language stand taller than
                                // its words.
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

                                // A click chooses the period. Off under the
                                // shortcuts, so the click that closes them
                                // doesn't choose the period under it as well.
                                TapHandler { enabled: !view.window.helpVisible; onTapped: view.choose(period.index) }
                            }
                        }
                    }
                }
            }

            // The total of the chosen period, the time its finished focus
            // sessions add up to, and how it compares with as many days
            // before; all time has none before it, and says since when it
            // runs. Beside it, or under it where the page is one column,
            // three figures: the sessions, the time a day on average, and
            // the days in a row with a session, or for all time the most
            // there have been.
            Item {
                id: lead
                width: parent.width
                y: header.y + header.height + view.grow(24, 0.03, 48)
                height: content.wide ? Math.max(total.height, figures.height) : total.height + 20 + figures.height

                Column {
                    id: total
                    anchors.left: parent.left
                    width: content.first
                    y: content.wide ? lead.height - height : 0
                    spacing: 4

                    // Written smaller where it is too long for the room, as
                    // a time of a hundred hours and more may be.
                    Label {
                        objectName: "total"
                        anchors.left: parent.left
                        width: total.width
                        horizontalAlignment: Text.AlignLeft
                        fontSizeMode: Text.HorizontalFit
                        minimumPixelSize: 24
                        textFormat: Text.PlainText
                        text: view.window.span(stats.minutes)
                        font.pixelSize: view.grow(48, 0.04, 72)
                        font.weight: Font.Light
                        font.letterSpacing: -0.5
                        font.features: { "tnum": 1 }
                        color: theme.foreground
                    }
                    Row {
                        anchors.left: parent.left
                        visible: comparison.text !== ""
                        spacing: 6

                        // An arrow up for more than before, and down for
                        // less; none for as much, or for all time.
                        Shape {
                            id: arrow
                            objectName: "arrow"
                            readonly property int difference: view.days > 0 ? stats.minutes - stats.before : 0
                            visible: difference !== 0
                            anchors.verticalCenter: parent.verticalCenter
                            width: 12
                            height: 12
                            rotation: difference < 0 ? 180 : 0
                            preferredRendererType: Shape.CurveRenderer
                            ShapePath {
                                strokeColor: view.window.soft(0.65)
                                strokeWidth: 1.5
                                fillColor: "transparent"
                                capStyle: ShapePath.RoundCap
                                joinStyle: ShapePath.RoundJoin
                                startX: 6; startY: 10
                                PathLine { x: 6; y: 2 }
                                PathMove { x: 2.5; y: 5.5 }
                                PathLine { x: 6; y: 2 }
                                PathLine { x: 9.5; y: 5.5 }
                            }
                        }
                        // Where neither period has a session there is
                        // nothing to compare, and the line is left out. All
                        // time says the day its history begins with, with
                        // the year where that isn't today's; a history with
                        // no session begins on no day, a date that is not a
                        // number, and has no line either.
                        Label {
                            id: comparison
                            objectName: "comparison"
                            width: Math.min(implicitWidth, total.width - (arrow.visible ? arrow.width + 6 : 0))
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            text: {
                                translator.language
                                if (view.days === 0) {
                                    if (isNaN(stats.first) || stats.bars.length === 0)
                                        return ""
                                    const today = stats.bars[stats.bars.length - 1].ends
                                    return qsTr("Since %1").arg(view.dateOf(stats.first, true, stats.first.getFullYear() !== today.getFullYear()))
                                }
                                if (stats.minutes === 0 && stats.before === 0)
                                    return ""
                                const days = view.window.digits(view.days)
                                return arrow.difference > 0 ? qsTr("%1 more than the %2 days before").arg(view.window.span(arrow.difference)).arg(days)
                                    : arrow.difference < 0 ? qsTr("%1 less than the %2 days before").arg(view.window.span(-arrow.difference)).arg(days)
                                    : qsTr("As much as the %1 days before").arg(days)
                            }
                            font.pixelSize: 13
                            color: view.window.soft(0.65)
                        }
                    }
                }

                Row {
                    id: figures
                    anchors.right: parent.right
                    width: content.second
                    y: content.wide ? lead.height - height : total.height + 20
                    spacing: 12

                    Figure {
                        objectName: "count"
                        figure: view.window.digits(stats.sessions)
                        caption: qsTr("sessions", "", stats.sessions)
                    }
                    Figure {
                        objectName: "daily"
                        figure: view.window.span(stats.daily)
                        caption: qsTr("a day on average")
                    }
                    Figure {
                        objectName: "run"
                        figure: {
                            translator.language
                            return qsTr("%Ln days", "", view.days > 0 ? stats.run : stats.longest)
                        }
                        caption: view.days > 0 ? qsTr("in a row") : qsTr("longest run")
                    }
                }
            }

            // The charts: the focus day by day, and the hours it was in.
            Column {
                id: charts
                anchors.left: parent.left
                width: content.first
                y: lead.y + lead.height

                Section {
                    objectName: "dayByDay"
                    title: view.days > 0 ? qsTr("Day by day") : qsTr("Week by week")
                    // On how many of the period's days, or sevens, there was
                    // any focus, as the stats count them: of the whole
                    // period, however many bars the chart has room for.
                    // With the pointer on a bar, that bar's days and what
                    // they had.
                    takeaway: {
                        translator.language
                        const bar = view.hoveredBar >= 0 && view.hoveredBar < chart.bars.length ? chart.bars[view.hoveredBar] : null
                        if (bar) {
                            const when = view.days > 0 ? view.dateOf(bar.begins, true, chart.yearsDiffer)
                                : qsTr("The %1 days from %2").arg(view.window.digits(7)).arg(view.dateOf(bar.begins, false, chart.yearsDiffer))
                            return view.capitalized(when) + " · "
                                + (bar.minutes > 0 ? view.window.span(bar.minutes) + " · " + view.window.sessions(bar.sessions) : qsTr("no focus"))
                        }
                        if (stats.minutes === 0)
                            return ""
                        const on = stats.barsWithFocus
                        return view.days > 0 ? qsTr("Focus on %Ln of the %1 days", "", on).arg(view.window.digits(stats.barsInPeriod))
                            : on === stats.barsInPeriod ? qsTr("Focus in each of the %Ln weeks", "", on)
                            : qsTr("Focus in %Ln of the %1 weeks", "", on).arg(view.window.digits(stats.barsInPeriod))
                    }

                    // How much was focused from day to day: a bar for each
                    // day of the period, the first day's first and today's
                    // last, as tall as the day's minutes; for all time a bar
                    // for every seven days. The tallest has its time over it,
                    // and a line across the bars stands at their average.
                    // The last seven days have the day of the week under each
                    // bar, today's marked; the others are too many for that,
                    // and have the dates at both ends.
                    Item {
                        id: chart
                        objectName: "days"
                        width: parent.width
                        height: plot.height + 1 + 6 + small.height

                        // The bars there is room for. All time can have more
                        // sevens than can be told apart, at four pixels each:
                        // then it has the latest of them, as many as there is
                        // room for, and its first date says where they begin.
                        readonly property int fit: Math.max(1, Math.floor(plot.width / 4))
                        readonly property var bars: stats.bars.length > fit ? stats.bars.slice(stats.bars.length - fit) : stats.bars
                        // Whether each bar has a day of the week under it:
                        // those of the last seven days do.
                        readonly property bool daily: view.days === 7
                        // The most minutes a bar has, which the tallest stand
                        // for, and the tallest bar, the latest of those as
                        // tall; -1 where no bar has any minutes.
                        readonly property int most: bars.reduce((most, bar) => Math.max(most, bar.minutes), 0)
                        readonly property int tallest: {
                            let tallest = -1
                            for (let i = 0; i < bars.length; ++i) {
                                if (most > 0 && bars[i].minutes === most)
                                    tallest = i
                            }
                            return tallest
                        }
                        // What the bars have on average, which the line
                        // across them stands at.
                        readonly property real average: bars.length > 0 ? bars.reduce((sum, bar) => sum + bar.minutes, 0) / bars.length : 0
                        // How high a time stands over the ground: the tallest
                        // bar takes most of the plot, which leaves room for
                        // its time over it.
                        function heightOf(minutes) {
                            return most > 0 ? plot.height * 0.86 * minutes / most : 0
                        }
                        // Whether the first day and today are of different
                        // years, which their dates then say.
                        readonly property bool yearsDiffer: bars.length > 0 && bars[0].begins.getFullYear() !== bars[bars.length - 1].ends.getFullYear()
                        // The format the days of the week are named in under
                        // the bars: as the language shortens them, or by
                        // their narrowest name where one of those is too wide
                        // for its room.
                        readonly property int dayFormat: {
                            translator.language
                            const room = bars.length > 0 ? plot.width / bars.length - 8 : 0
                            for (let day = 0; day < 7; ++day) {
                                if (small.advanceWidth(Qt.locale().dayName(day, Locale.ShortFormat)) > room)
                                    return Locale.NarrowFormat
                            }
                            return Locale.ShortFormat
                        }

                        // The room the bars stand in, with a gutter at its
                        // end for the word that names the line across them.
                        Item {
                            id: plot
                            objectName: "plot"
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.rightMargin: 30
                            height: view.grow(118, 0.1, 200)

                            Row {
                                anchors.fill: parent

                                Repeater {
                                    model: chart.bars
                                    delegate: Item {
                                        id: day
                                        objectName: "day"
                                        required property int index
                                        required property var modelData
                                        readonly property bool today: index === chart.bars.length - 1
                                        width: plot.width / chart.bars.length
                                        height: plot.height

                                        // The pointer on a bar has the line
                                        // over the chart say what it had,
                                        // and the other bars step back.
                                        HoverHandler {
                                            onHoveredChanged: {
                                                if (hovered)
                                                    view.hoveredBar = day.index
                                                else if (view.hoveredBar === day.index)
                                                    view.hoveredBar = -1
                                            }
                                        }

                                        Rectangle {
                                            id: bar
                                            objectName: "bar"
                                            anchors.horizontalCenter: parent.horizontalCenter
                                            y: plot.height - height
                                            width: Math.max(1, Math.min(24, day.width * 0.62))
                                            height: day.modelData.minutes > 0 ? Math.max(2, chart.heightOf(day.modelData.minutes)) : 0
                                            topLeftRadius: Math.min(4, width / 2)
                                            topRightRadius: Math.min(4, width / 2)
                                            color: theme.accent
                                            opacity: view.hoveredBar >= 0 && view.hoveredBar !== day.index ? 0.35 : 1
                                        }
                                        // The tallest bar's time, in one line
                                        // that may stand over its neighbours,
                                        // but never past the ends of the
                                        // room the bars stand in.
                                        Label {
                                            objectName: "above"
                                            visible: text !== ""
                                            x: Math.max(-day.x, Math.min(plot.width - day.x - width, (day.width - width) / 2))
                                            anchors.bottom: bar.top
                                            anchors.bottomMargin: 3
                                            textFormat: Text.PlainText
                                            text: day.index === chart.tallest ? view.window.span(day.modelData.minutes) : ""
                                            font.pixelSize: 11
                                            font.features: { "tnum": 1 }
                                            color: view.window.soft(0.65)
                                        }
                                        Label {
                                            objectName: "under"
                                            visible: text !== ""
                                            anchors.horizontalCenter: parent.horizontalCenter
                                            y: plot.height + 1 + 6
                                            textFormat: Text.PlainText
                                            text: {
                                                translator.language
                                                return chart.daily ? Qt.locale().dayName(day.modelData.begins.getDay(), chart.dayFormat) : ""
                                            }
                                            font.pixelSize: 11
                                            font.weight: day.today ? Font.DemiBold : Font.Normal
                                            color: day.today ? theme.foreground : view.window.soft(0.65)
                                        }
                                    }
                                }
                            }
                        }

                        // The line the bars stand on.
                        Rectangle {
                            objectName: "axis"
                            y: plot.height
                            width: parent.width
                            height: 1
                            color: view.window.ink(0.15)
                        }
                        // The line across the bars at their average, with its
                        // word in the gutter; none where no bar has any time.
                        Rectangle {
                            id: average
                            objectName: "average"
                            visible: chart.most > 0
                            anchors.left: parent.left
                            y: Math.round(plot.height - chart.heightOf(chart.average))
                            width: plot.width
                            height: 1
                            color: view.window.ink(0.45)
                        }
                        Label {
                            objectName: "avg"
                            visible: average.visible
                            anchors.right: parent.right
                            y: average.y - height / 2
                            textFormat: Text.PlainText
                            text: qsTr("avg")
                            font.pixelSize: 10
                            color: view.window.soft(0.65)
                        }
                        // The first day of the bars and today, at the ends of
                        // the line they stand on, where the bars have no words
                        // of their own.
                        Label {
                            objectName: "since"
                            visible: text !== ""
                            anchors.left: parent.left
                            y: plot.height + 1 + 6
                            textFormat: Text.PlainText
                            text: !chart.daily && chart.bars.length > 0 ? view.dateOf(chart.bars[0].begins, false, chart.yearsDiffer) : ""
                            font.pixelSize: 11
                            color: view.window.soft(0.65)
                        }
                        Label {
                            objectName: "until"
                            visible: text !== ""
                            anchors.right: plot.right
                            y: plot.height + 1 + 6
                            textFormat: Text.PlainText
                            text: !chart.daily && chart.bars.length > 0 ? view.dateOf(chart.bars[chart.bars.length - 1].ends, false, chart.yearsDiffer) : ""
                            font.pixelSize: 11
                            color: view.window.soft(0.65)
                        }
                    }
                }

                Section {
                    objectName: "whenYouFocus"
                    title: qsTr("When you focus")
                    // The two hours of the day that had the most of the
                    // period's focus; with the pointer on an hour, that
                    // hour of that day and what it had.
                    takeaway: {
                        translator.language
                        if (view.hoveredHour >= 0 && view.hoveredDay >= 0) {
                            const hour = stats.hours[view.hoveredHour]
                            const minutes = hour.minutes[(view.hoveredDay + 6) % 7]
                            const day = view.days === 7 ? Qt.locale().dayName(view.hoveredDay, Locale.LongFormat) : view.everyDay(view.hoveredDay)
                            return view.capitalized(qsTr("%1, %2 to %3").arg(day).arg(view.clockTime(hour.clock)).arg(view.clockTime(hour.clock + 1)))
                                + " · " + (minutes > 0 ? view.window.span(minutes) : qsTr("no focus"))
                        }
                        if (stats.busiest < 0)
                            return ""
                        const clock = stats.hours[stats.busiest].clock
                        return qsTr("Busiest from %1 to %2, with %3 of the focus").arg(view.clockTime(clock)).arg(view.clockTime(clock + 2))
                            .arg(qsTr("%1%").arg(view.window.digits(stats.busiestShare)))
                    }

                    // When the focus was: a row for each day of the week, in
                    // the order the language's week has them, with a cell
                    // for each hour of the day, as strong as its minutes;
                    // over the rows, the minutes of each hour on all the
                    // days, the two busiest marked. The hours from seven in
                    // the morning to eleven at night are there whatever the
                    // focus was, and those before and after where the focus
                    // was in them; those after midnight, up to four, are the
                    // evening's, at the end of the row of the day before.
                    Item {
                        id: grid
                        objectName: "hours"
                        width: parent.width
                        height: histogram.height + 7 * (2 + cell) + 6 + 12

                        // The places of the first hour and the last among
                        // the stats' hours, which begin at four.
                        readonly property int from: {
                            for (let place = 0; place < 3; ++place) {
                                if (stats.hours[place].minutes.some(minutes => minutes > 0))
                                    return place
                            }
                            return 3
                        }
                        readonly property int to: {
                            for (let place = 23; place > 18; --place) {
                                if (stats.hours[place].minutes.some(minutes => minutes > 0))
                                    return place
                            }
                            return 18
                        }
                        readonly property var shown: stats.hours.slice(from, to + 1)
                        // The days of the week from the top, Sunday as 0 and
                        // Monday as 1, as dayName() counts them. English
                        // weeks begin on Monday.
                        readonly property var weekdays: {
                            translator.language
                            const first = translator.language === "en" ? 1 : Qt.locale().firstDayOfWeek
                            return [0, 1, 2, 3, 4, 5, 6].map(day => (first + day) % 7)
                        }
                        // Each hour's minutes on all of the days, and the
                        // most of those, and the most one hour has on one
                        // day, which the strongest cell stands for.
                        readonly property var totals: shown.map(hour => hour.minutes.reduce((sum, minutes) => sum + minutes, 0))
                        readonly property int mostInAnHour: Math.max(1, ...totals)
                        readonly property int mostInACell: Math.max(1, ...shown.map(hour => Math.max(...hour.minutes)))
                        // The room the names of the days take, and each hour's,
                        // with the gap before it.
                        readonly property real names: 34
                        readonly property real column: (width - names) / shown.length - 2
                        readonly property real cell: view.grow(14, 0.014, 24)
                        // The format the days are named in: as the language
                        // shortens them, or by their narrowest name where
                        // one of those is too wide for its room.
                        readonly property int dayFormat: {
                            translator.language
                            for (let day = 0; day < 7; ++day) {
                                if (tickMetrics.advanceWidth(Qt.locale().dayName(day, Locale.ShortFormat)) > names - 4)
                                    return Locale.NarrowFormat
                            }
                            return Locale.ShortFormat
                        }
                        FontMetrics {
                            id: tickMetrics
                            font.family: view.window.font.family
                            font.pixelSize: 10
                        }

                        Row {
                            id: histogram
                            objectName: "histogram"
                            anchors.left: parent.left
                            height: view.grow(36, 0.04, 64)
                            spacing: 2

                            Item { width: grid.names - 2; height: 1 }
                            Repeater {
                                model: grid.shown.length
                                delegate: Item {
                                    id: hourOfAllDays
                                    required property int index
                                    readonly property int place: grid.from + index
                                    // While the hours shown change, an hour
                                    // may be asked for that is gone.
                                    readonly property int minutes: grid.totals[index] ?? 0
                                    width: grid.column
                                    height: histogram.height

                                    Rectangle {
                                        objectName: "hourBar"
                                        // The hour of the clock it begins at.
                                        readonly property int clock: stats.hours[hourOfAllDays.place].clock
                                        readonly property bool busiest: hourOfAllDays.place === stats.busiest || hourOfAllDays.place === stats.busiest + 1
                                        anchors.bottom: parent.bottom
                                        width: parent.width
                                        height: hourOfAllDays.minutes > 0 ? Math.max(2, parent.height * hourOfAllDays.minutes / grid.mostInAnHour) : 0
                                        topLeftRadius: Math.min(2, width / 2)
                                        topRightRadius: Math.min(2, width / 2)
                                        color: theme.accent
                                        opacity: busiest && stats.busiest >= 0 ? 1 : 0.4
                                    }
                                }
                            }
                        }

                        Column {
                            anchors.left: parent.left
                            y: histogram.height
                            topPadding: 2
                            spacing: 2

                            Repeater {
                                model: grid.weekdays
                                delegate: Row {
                                    id: weekday
                                    objectName: "weekday"
                                    required property int modelData
                                    // The day's place among the stats', which
                                    // begin with Monday.
                                    readonly property int day: (modelData + 6) % 7
                                    spacing: 2

                                    Label {
                                        objectName: "dayName"
                                        width: grid.names - 2
                                        height: grid.cell
                                        verticalAlignment: Text.AlignVCenter
                                        horizontalAlignment: Text.AlignLeft
                                        textFormat: Text.PlainText
                                        text: {
                                            translator.language
                                            return Qt.locale().dayName(weekday.modelData, grid.dayFormat)
                                        }
                                        font.pixelSize: 10
                                        color: view.window.soft(0.65)
                                    }
                                    Repeater {
                                        model: grid.shown
                                        delegate: Rectangle {
                                            id: hour
                                            objectName: "cell"
                                            required property int index
                                            required property var modelData
                                            // The hour of the clock it begins at,
                                            // and the minutes of it on that day.
                                            readonly property int clock: modelData.clock
                                            readonly property int minutes: modelData.minutes[weekday.day]
                                            readonly property bool hovered: view.hoveredHour === grid.from + index && view.hoveredDay === weekday.modelData
                                            width: grid.column
                                            height: grid.cell
                                            radius: 2
                                            color: minutes > 0 ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.2 + 0.8 * minutes / grid.mostInACell)
                                                : view.window.ink(0.06)

                                            HoverHandler {
                                                onHoveredChanged: {
                                                    if (hovered) {
                                                        view.hoveredHour = grid.from + hour.index
                                                        view.hoveredDay = weekday.modelData
                                                    } else if (hour.hovered) {
                                                        view.hoveredHour = -1
                                                        view.hoveredDay = -1
                                                    }
                                                }
                                            }
                                            // The hour the pointer is on.
                                            Rectangle {
                                                objectName: "outline"
                                                visible: hour.hovered
                                                x: -1
                                                y: -1
                                                width: parent.width + 2
                                                height: parent.height + 2
                                                radius: 3
                                                color: "transparent"
                                                border.width: 1
                                                border.color: theme.foreground
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // Every third hour of the clock, as the language
                        // writes a time, where its hour begins.
                        Row {
                            anchors.left: parent.left
                            y: grid.height - 12
                            spacing: 2

                            Item { width: grid.names - 2; height: 1 }
                            Repeater {
                                model: grid.shown
                                delegate: Item {
                                    required property var modelData
                                    width: grid.column
                                    height: 12

                                    Label {
                                        objectName: "tick"
                                        visible: text !== ""
                                        anchors.horizontalCenter: parent.left
                                        anchors.horizontalCenterOffset: -1
                                        textFormat: Text.PlainText
                                        text: parent.modelData.clock % 3 === 0 ? view.clockTime(parent.modelData.clock) : ""
                                        font.pixelSize: 10
                                        font.features: { "tnum": 1 }
                                        color: view.window.soft(0.65)
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // What the focus went to: a row for each group, the most minutes
            // first.
            Column {
                id: groups
                anchors.right: parent.right
                width: content.second
                y: content.wide ? charts.y : charts.y + charts.height

                Section {
                    id: whereItWent
                    objectName: "whereItWent"
                    title: qsTr("Where it went")
                    // The task with the most minutes, whatever its group:
                    // its name, cut short where the line has no room for
                    // it, and its time. Left out where no session had a
                    // task.
                    takeaway: {
                        translator.language
                        return stats.top.name !== undefined ? qsTr("Top task: %1, %2").arg(topName.elidedText).arg(view.window.span(stats.top.minutes)) : ""
                    }
                    gap: 10

                    TextMetrics {
                        id: topName
                        font.family: view.window.font.family
                        font.pixelSize: 14
                        text: stats.top.name !== undefined ? stats.top.name : ""
                        elide: Text.ElideRight
                        elideWidth: {
                            translator.language
                            return whereItWent.width - topLine.advanceWidth
                        }
                    }
                    TextMetrics {
                        id: topLine
                        font.family: view.window.font.family
                        font.pixelSize: 14
                        text: stats.top.name !== undefined ? qsTr("Top task: %1, %2").arg("").arg(view.window.span(stats.top.minutes)) : ""
                    }

                    // The widest a time and a share are written in these
                    // rows: the time of the whole period's hours and a
                    // minute short of the next, and a hundred percent, in
                    // the language and its digits. Every row keeps that room
                    // for each, so the times and the shares end in one line
                    // each.
                    TextMetrics {
                        id: widestTime
                        font.family: view.window.font.family
                        font.pixelSize: 12
                        font.features: { "tnum": 1 }
                        text: view.window.span(stats.minutes - stats.minutes % 60 + 59)
                    }
                    TextMetrics {
                        id: widestShare
                        font.family: view.window.font.family
                        font.pixelSize: 12
                        font.features: { "tnum": 1 }
                        text: qsTr("%1%").arg(view.window.digits(100))
                    }

                    Column {
                        id: rowsColumn
                        objectName: "groups"
                        width: parent.width
                        spacing: 2

                        // The room of the columns at the rows' end.
                        readonly property real times: Math.max(76, Math.ceil(widestTime.advanceWidth))
                        readonly property real shares: Math.max(30, Math.ceil(widestShare.advanceWidth))
                        // A spark is as wide as a part of the row, within
                        // bounds, and has a bar for each bar of the chart,
                        // the latest of them where it has no room for all:
                        // each at least a pixel wide. Every spark is measured
                        // against the most minutes a group has in one of
                        // those bars. Where it would leave a name too little
                        // room, the row has none.
                        readonly property real sparkWidth: Math.round(Math.max(64, Math.min(140, width * 0.18)))
                        readonly property int sparkFrom: Math.max(0, stats.bars.length - Math.min(chart.fit, Math.floor(sparkWidth)))
                        readonly property int sparkMost: Math.max(1, ...stats.bars.slice(sparkFrom).map(bar => bar.mostOfAGroup))
                        readonly property bool sparks: width - 24 - 12 - sparkWidth - times - shares - 4 * 6 >= 100

                        Repeater {
                            id: rowsRepeater
                            model: stats

                            // A row is a group's or, under a group that is
                            // open, a task's.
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
                                required property var spark
                                readonly property bool task: kind === "task"
                                width: rowsColumn.width
                                // A task's row is lower than a group's, with
                                // a slimmer bar: the tasks of a group stand
                                // close under it.
                                height: task ? 40 : 49

                                Rectangle {
                                    objectName: "cursor"
                                    anchors.fill: parent
                                    radius: theme.radius
                                    color: view.window.ink(0.08)
                                    visible: row.index === view.cursor
                                }

                                // A click does what Enter does, on the row
                                // clicked. Off under the shortcuts, so the
                                // click that closes them doesn't open the row
                                // under it as well.
                                TapHandler { enabled: !view.window.helpVisible; onTapped: view.openOrClose(row.index) }

                                RowLayout {
                                    id: words
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.leftMargin: 12
                                    anchors.rightMargin: 12
                                    y: row.task ? 6 : 9
                                    height: 20
                                    spacing: 6

                                    // A group that has tasks to open has a
                                    // chevron that points at its name, and
                                    // down to its tasks while it is open.
                                    Item {
                                        implicitWidth: 12
                                        implicitHeight: 12

                                        Shape {
                                            objectName: "chevron"
                                            visible: !row.task && row.kind !== "noTask"
                                            anchors.fill: parent
                                            rotation: row.open ? 90 : view.mirrored ? 180 : 0
                                            preferredRendererType: Shape.CurveRenderer
                                            ShapePath {
                                                strokeColor: view.window.soft(0.65)
                                                strokeWidth: 1.5
                                                fillColor: "transparent"
                                                capStyle: ShapePath.RoundCap
                                                joinStyle: ShapePath.RoundJoin
                                                startX: 4.5; startY: 2.5
                                                PathLine { x: 8; y: 6 }
                                                PathLine { x: 4.5; y: 9.5 }
                                            }
                                        }
                                    }

                                    // A repository goes by its owner and name,
                                    // and a task by its own, further in than
                                    // its group's; the other two groups have
                                    // the window's words for them. A name too
                                    // long for the row is cut short, never
                                    // wrapped, and starts on the left, which a
                                    // mirrored window turns to the right.
                                    Label {
                                        objectName: "name"
                                        Layout.fillWidth: true
                                        Layout.leftMargin: row.task ? 12 : 0
                                        textFormat: Text.PlainText
                                        text: row.kind === "repository" || row.task ? row.name
                                            : row.kind === "localTasks" ? qsTr("Local tasks") : qsTr("No task")
                                        horizontalAlignment: Text.AlignLeft
                                        elide: Text.ElideRight
                                        font.pixelSize: row.task ? 13 : 15
                                        color: row.task ? view.window.soft(0.65) : view.window.ink(0.85)
                                    }

                                    // What the group or the task had in each
                                    // of the chart's bars, in their order.
                                    Row {
                                        id: sparkBars
                                        objectName: "spark"
                                        readonly property var minutes: row.spark.slice(rowsColumn.sparkFrom)
                                        visible: rowsColumn.sparks
                                        Layout.preferredWidth: rowsColumn.sparkWidth
                                        Layout.preferredHeight: 14
                                        spacing: minutes.length > 20 ? 0 : 1

                                        Repeater {
                                            model: sparkBars.minutes
                                            delegate: Rectangle {
                                                objectName: "sparkBar"
                                                required property int index
                                                required property int modelData
                                                y: 14 - height
                                                width: (rowsColumn.sparkWidth - sparkBars.spacing * (sparkBars.minutes.length - 1)) / sparkBars.minutes.length
                                                height: modelData > 0 ? Math.max(2, Math.round(14 * modelData / rowsColumn.sparkMost)) : 1
                                                radius: 1
                                                color: modelData > 0 ? theme.accent : view.window.ink(0.1)
                                            }
                                        }
                                    }

                                    Label {
                                        objectName: "time"
                                        Layout.preferredWidth: rowsColumn.times
                                        horizontalAlignment: Text.AlignRight
                                        textFormat: Text.PlainText
                                        text: view.window.span(row.minutes)
                                        font.pixelSize: 12
                                        font.features: { "tnum": 1 }
                                        color: view.window.soft(0.65)
                                    }
                                    Label {
                                        objectName: "share"
                                        Layout.preferredWidth: rowsColumn.shares
                                        horizontalAlignment: Text.AlignRight
                                        textFormat: Text.PlainText
                                        text: qsTr("%1%").arg(view.window.digits(row.share))
                                        font.pixelSize: 12
                                        font.features: { "tnum": 1 }
                                        color: view.window.soft(0.65)
                                    }
                                }

                                // The bar in its track, under the name: as
                                // long as the row's minutes, the longest
                                // group's as long as the track.
                                Rectangle {
                                    objectName: "track"
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.leftMargin: 12 + 18
                                    anchors.rightMargin: 12
                                    y: words.y + words.height + (row.task ? 5 : 7)
                                    height: row.task ? 3 : 4
                                    radius: height / 2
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

                    // With no finished focus session in the chosen period
                    // there are no rows, and this line is in their place,
                    // naming the period: the first thing a new Pomo says of
                    // its stats.
                    Label {
                        objectName: "empty"
                        visible: stats.sessions === 0
                        width: parent.width
                        horizontalAlignment: Text.AlignLeft
                        wrapMode: Text.WordWrap
                        text: view.days > 0 ? qsTr("No focus sessions finished in the last %1 days.").arg(view.window.digits(view.days))
                            : qsTr("No focus sessions finished yet.")
                        color: view.window.soft(0.65)
                        font.pixelSize: 14
                    }
                }
            }
        }
    }

    // A figure beside the total: a number, or a time, over the words that
    // say what it counts. A figure too wide for its room is written smaller,
    // and words too long for one line take a second.
    component Figure: Column {
        property string figure
        property string caption
        width: (figures.width - 2 * figures.spacing) / 3
        spacing: 2

        Label {
            objectName: "figure"
            width: parent.width
            horizontalAlignment: Text.AlignLeft
            elide: Text.ElideRight
            fontSizeMode: Text.HorizontalFit
            minimumPixelSize: 12
            textFormat: Text.PlainText
            text: parent.figure
            font.pixelSize: 18
            font.weight: Font.Medium
            font.features: { "tnum": 1 }
            color: theme.foreground
        }
        Label {
            objectName: "caption"
            width: parent.width
            horizontalAlignment: Text.AlignLeft
            wrapMode: Text.WordWrap
            maximumLineCount: 2
            elide: Text.ElideRight
            textFormat: Text.PlainText
            text: parent.caption
            font.pixelSize: 12
            color: view.window.soft(0.65)
        }
    }

    // A part of the page under a line of its own: its title, a line that
    // says what it shows of the period, and what it shows. The line is left
    // out where the period has nothing to say.
    component Section: Item {
        id: section
        property string title
        property string takeaway
        // How far under that line what the section shows begins.
        property real gap: 14
        default property alias shown: body.data
        width: parent ? parent.width : 0
        height: body.y + body.height

        Rectangle {
            objectName: "hairline"
            y: 24
            width: parent.width
            height: 1
            color: view.window.ink(0.08)
        }
        Label {
            id: title
            objectName: "title"
            anchors.left: parent.left
            anchors.right: parent.right
            y: 24 + 1 + 20
            horizontalAlignment: Text.AlignLeft
            elide: Text.ElideRight
            textFormat: Text.PlainText
            text: section.title
            font.pixelSize: 11
            font.weight: Font.DemiBold
            font.letterSpacing: 1
            font.capitalization: Font.AllUppercase
            lineHeight: 14
            lineHeightMode: Text.FixedHeight
            color: view.window.soft(0.65)
        }
        // One line, in a smaller hand where it would not fit, and cut short
        // where it would not fit even so.
        Label {
            id: takeaway
            objectName: "takeaway"
            visible: text !== ""
            anchors.left: parent.left
            anchors.right: parent.right
            y: title.y + 14 + 4
            horizontalAlignment: Text.AlignLeft
            elide: Text.ElideRight
            fontSizeMode: Text.HorizontalFit
            minimumPixelSize: 11
            textFormat: Text.PlainText
            text: section.takeaway
            font.pixelSize: 14
            lineHeight: 20
            lineHeightMode: Text.FixedHeight
            color: view.window.ink(0.85)
        }
        Item {
            id: body
            y: (takeaway.visible ? takeaway.y + 20 : title.y + 14) + section.gap
            width: parent.width
            height: childrenRect.height
        }
    }
}
