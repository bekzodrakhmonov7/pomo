import QtQuick
import qs.Commons
import qs.Commons as Commons

// A button of an icon and a word. The cursor and the main action are told
// apart by the frame, as in the shell.
Rectangle {
  id: button

  property string text: ""
  property string iconText: ""
  property string tooltipText: ""
  property bool active: false
  property bool hasCursor: false
  property bool bordered: false
  property bool leftAlign: false
  property color foreground: Commons.Color.foreground
  property string fontFamily: Style.font.family
  property real fontSize: Style.font.body
  property real iconSize: Style.font.title
  property real horizontalPadding: Style.spacing.controlPaddingX
  property real verticalPadding: Style.spacing.controlPaddingY

  signal clicked()
  signal hovered(bool isHovered)

  implicitWidth: row.implicitWidth + horizontalPadding * 2
  implicitHeight: row.implicitHeight + verticalPadding * 2
  color: hasCursor ? Qt.rgba(foreground.r, foreground.g, foreground.b, 0.12) : "transparent"
  border.width: bordered || hasCursor ? 1 : 0
  border.color: Qt.rgba(foreground.r, foreground.g, foreground.b, hasCursor ? 1 : active ? 0.6 : 0.25)

  Row {
    id: row
    x: button.leftAlign ? button.horizontalPadding : Math.round((button.width - width) / 2)
    anchors.verticalCenter: parent.verticalCenter
    spacing: Style.space(6)

    Text {
      visible: text !== ""
      anchors.verticalCenter: parent.verticalCenter
      textFormat: Text.PlainText
      text: button.iconText
      color: button.foreground
      font.family: button.fontFamily
      font.pixelSize: button.iconSize
    }

    Text {
      // No wider than the button leaves it, so a long word is seen to be cut.
      width: Math.min(implicitWidth, Math.max(0, button.width - button.horizontalPadding * 2 - x))
      anchors.verticalCenter: parent.verticalCenter
      textFormat: Text.PlainText
      text: button.text
      color: button.foreground
      font.family: button.fontFamily
      font.pixelSize: button.fontSize
      elide: Text.ElideRight
    }
  }

  MouseArea {
    anchors.fill: parent
    hoverEnabled: true
    onContainsMouseChanged: button.hovered(containsMouse)
    onClicked: button.clicked()
  }
}
