import QtQuick
import qs.Commons as Commons

Rectangle {
  property color foreground: Commons.Color.foreground

  width: parent ? parent.width : 0
  height: 1
  color: Qt.rgba(foreground.r, foreground.g, foreground.b, 0.12)
}
