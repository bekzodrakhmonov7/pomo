import QtQuick
import qs.Commons
import qs.Commons as Commons

// The head of a card: an icon, a title over a quieter line, and a control at
// the far end.
Item {
  id: hero

  property Component iconComponent: null
  property string title: ""
  property string meta: ""
  property color foreground: Commons.Color.foreground
  property string fontFamily: Style.font.family
  property real iconOpacity: 1.0
  property Component trailingControl: null

  width: parent ? parent.width : 0
  implicitHeight: Math.max(icon.height, words.implicitHeight, trailing.height)

  Loader {
    id: icon
    anchors.verticalCenter: parent.verticalCenter
    sourceComponent: hero.iconComponent
    opacity: hero.iconOpacity
  }

  Column {
    id: words
    anchors.left: icon.right
    anchors.leftMargin: Style.heroTitleInset(icon.width)
    anchors.right: trailing.left
    anchors.rightMargin: Style.space(12)
    anchors.verticalCenter: parent.verticalCenter

    Text {
      width: parent.width
      textFormat: Text.PlainText
      text: hero.title
      color: hero.foreground
      font.family: hero.fontFamily
      font.pixelSize: Style.font.title
      font.bold: true
      elide: Text.ElideRight
    }

    Text {
      width: parent.width
      textFormat: Text.PlainText
      text: hero.meta
      color: Qt.darker(hero.foreground, 1.4)
      font.family: hero.fontFamily
      font.pixelSize: Style.font.bodySmall
      elide: Text.ElideRight
    }
  }

  Loader {
    id: trailing
    anchors.right: parent.right
    anchors.verticalCenter: parent.verticalCenter
    sourceComponent: hero.trailingControl
  }
}
