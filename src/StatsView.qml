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

    // What the focus went to: a row for each group, in the room that is
    // left.
    Item {
        Layout.fillWidth: true
        Layout.fillHeight: true

        ListView {
            id: list
            anchors.fill: parent
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            spacing: 2
            model: stats

            delegate: Item {
                id: row
                objectName: "group"
                required property int index
                required property string kind
                required property string name
                required property int minutes
                required property int share
                required property real length
                width: ListView.view.width
                height: 48

                ColumnLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    anchors.topMargin: 9
                    anchors.bottomMargin: 9
                    spacing: 6

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10

                        // A repository goes by its owner and name; the
                        // other two groups have the window's words for
                        // them. A name too long for the row is cut short,
                        // never wrapped, and starts on the left, which a
                        // mirrored window turns to the right.
                        Label {
                            objectName: "name"
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            text: row.kind === "repository" ? row.name
                                : row.kind === "localTasks" ? qsTr("Local tasks") : qsTr("No task")
                            horizontalAlignment: Text.AlignLeft
                            elide: Text.ElideRight
                            font.pixelSize: 15
                            color: view.window.ink(0.85)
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
                        implicitHeight: 6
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

        // With no finished focus session in those days there are no rows,
        // and this line is in their place: the first thing a new Pomo says
        // of its stats.
        Label {
            objectName: "empty"
            visible: stats.sessions === 0
            anchors.centerIn: parent
            width: Math.min(implicitWidth, parent.width)
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: qsTr("No focus sessions finished in the last %1 days.").arg(view.window.digits(7))
            color: view.window.soft(0.65)
            font.pixelSize: 14
        }
    }
}
