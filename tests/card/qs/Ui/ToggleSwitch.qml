import QtQuick
import qs.Commons
import qs.Commons as Commons

// A switch: a track, a knob at the end that says on, and a ring for the cursor.
Item {
  id: toggle

  property bool checked: false
  property bool interactive: true
  property bool hasCursor: false
  property bool cursorRing: interactive
  property int cursorPad: Style.space(6)
  property int trackHeight: 22
  property color foreground: Commons.Color.foreground

  readonly property int pad: cursorRing ? cursorPad : 0

  implicitWidth: Math.round(trackHeight * 1.9) + pad * 2
  implicitHeight: trackHeight + pad * 2

  Rectangle {
    anchors.fill: parent
    visible: toggle.cursorRing && toggle.hasCursor
    color: "transparent"
    border.width: 1
    border.color: toggle.foreground
  }

  Rectangle {
    id: track
    anchors.fill: parent
    anchors.margins: toggle.pad
    color: Qt.rgba(toggle.foreground.r, toggle.foreground.g, toggle.foreground.b, toggle.checked ? 0.45 : 0.12)

    Rectangle {
      x: toggle.checked ? parent.width - width - 2 : 2
      y: 2
      width: height
      height: parent.height - 4
      color: toggle.foreground
    }
  }
}
