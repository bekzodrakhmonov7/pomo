pragma Singleton
import QtQuick

// The colors Card.qml reads, fixed: the rig follows no theme.
QtObject {
  readonly property color background: "#1e1e2e"
  readonly property color foreground: "#cdd6f4"
  readonly property color accent: "#89b4fa"
  readonly property color urgent: "#f38ba8"
  readonly property QtObject popups: QtObject {
    readonly property color text: "#cdd6f4"
  }
}
