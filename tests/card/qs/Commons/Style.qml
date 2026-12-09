pragma Singleton
import QtQuick

// What Card.qml reads of the shell's Style, at the sizes the shell has before
// a theme or a setting changes them.
QtObject {
  readonly property QtObject font: QtObject {
    readonly property string family: "monospace"
    readonly property int caption: 10
    readonly property int bodySmall: 11
    readonly property int body: 12
    readonly property int title: 14
    readonly property int display: 24
    readonly property int displayLarge: 28
  }
  readonly property QtObject spacing: QtObject {
    readonly property int controlPaddingX: 10
    readonly property int controlPaddingY: 6
  }
  readonly property int cornerRadius: 0

  function space(px) { return Math.max(0, Math.round(px)) }
  // No motion, so a picture never catches the rail halfway.
  function duration(ms) { return 0 }
  function heroTitleInset(iconWidth) { return space(14) + Math.max(0, Math.round(font.display * 7 / 6) - iconWidth) }
  function selectedStateColor(foreground, accent) { return foreground }
}
