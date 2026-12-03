import QtQuick
import Quickshell
import Quickshell.Io
import qs.Commons
import qs.Commons as Commons
import qs.Ui

// The running Pomo timer, in the bar. Pomo writes its state to
// $XDG_RUNTIME_DIR/pomo/state.json whenever it changes; the widget counts
// down to the end time itself, so the file isn't rewritten every second.
// It hides when Pomo isn't open.
//
// Left click starts or pauses, middle click skips, right click opens Pomo.
BarWidget {
  id: root
  moduleName: "pomo.timer"

  Commons.Translations { id: strings; directory: Qt.resolvedUrl("i18n") }

  readonly property string statePath: (Quickshell.env("XDG_RUNTIME_DIR") || "/tmp") + "/pomo/state.json"

  property var state: null
  property real now: Date.now()

  readonly property bool running: state !== null && state.running === true
  readonly property bool onBreak: state !== null && state.phase !== "focus"
  readonly property int remaining: {
    if (state === null) return 0
    if (!running) return Math.max(0, Number(state.remaining) || 0)
    return Math.max(0, Math.ceil((Number(state.endsAt) - now) / 1000))
  }

  function clock(seconds) {
    var m = Math.floor(seconds / 60), s = seconds % 60
    return I18n.formatNumber(m) + ":" + (s < 10 ? I18n.formatNumber(0) : "") + I18n.formatNumber(s)
  }

  // Only numbers and known phase names are kept, so nothing from the file
  // reaches the bar as markup or as an unbounded string.
  function parse(text) {
    try {
      var data = JSON.parse(String(text || ""))
      if (!data || typeof data !== "object") throw "not an object"
      var phase = ["focus", "short_break", "long_break"].indexOf(data.phase) >= 0 ? data.phase : "focus"
      root.state = {
        phase: phase,
        running: data.running === true,
        endsAt: Number(data.endsAt) || 0,
        remaining: Math.min(86400, Math.max(0, Number(data.remaining) || 0)),
        cyclePosition: Math.min(99, Math.max(1, Number(data.cyclePosition) || 1)),
        cycleLength: Math.min(99, Math.max(1, Number(data.cycleLength) || 4)),
        pid: Math.max(0, Math.floor(Number(data.pid) || 0))
      }
      root.now = Date.now()
    } catch (e) {
      root.state = null
    }
  }

  function phaseName() {
    if (!state) return ""
    if (state.phase === "short_break") return strings.t("phase.shortBreak")
    if (state.phase === "long_break") return strings.t("phase.longBreak")
    return strings.t("phase.focus")
  }

  // A Pomo that was killed or crashed can't remove its file, so the widget
  // also checks that the process that wrote it is still there.
  property bool alive: false

  visible: state !== null && alive
  implicitWidth: visible ? button.implicitWidth : 0
  implicitHeight: visible ? button.implicitHeight : 0

  FileView {
    id: stateFile
    path: root.statePath
    watchChanges: true
    printErrors: false
    onFileChanged: reload()
    onLoaded: root.parse(text())
    onLoadFailed: root.state = null
  }

  FileView {
    id: processFile
    path: root.state && root.state.pid > 0 ? "/proc/" + root.state.pid + "/comm" : ""
    printErrors: false
    onLoaded: root.alive = text().trim() === "pomo"
    onLoadFailed: root.alive = false
    onPathChanged: if (path === "") root.alive = false
  }

  // Pomo replaces the file atomically, which can drop the inotify watch, and
  // a Pomo started after the shell creates it fresh; a slow re-read covers both.
  Timer {
    interval: 3000
    running: true
    repeat: true
    onTriggered: {
      stateFile.reload()
      if (processFile.path !== "") processFile.reload()
    }
  }

  // Ticks only while the timer runs, so a paused Pomo costs nothing.
  Timer {
    interval: 1000
    running: root.running
    repeat: true
    triggeredOnStart: true
    onTriggered: root.now = Date.now()
  }

  ShellIpc {
    target: "pomo.timer"
    function refresh(): void { stateFile.reload() }
  }

  WidgetButton {
    id: button
    anchors.fill: parent
    bar: root.bar
    // A vertical bar has room for the minutes only.
    text: root.vertical
      ? I18n.formatNumber(Math.ceil(root.remaining / 60))
      : (root.onBreak ? "  " : "  ") + root.clock(root.remaining)
    dimmed: !root.running
    horizontalMargin: 8.75
    verticalPadding: 8.75
    tooltipText: strings.t(root.running ? "tooltip.running" : "tooltip.paused")
      .arg(root.phaseName())
      .arg(I18n.formatNumber(root.state ? root.state.cyclePosition : 1))
      .arg(I18n.formatNumber(root.state ? root.state.cycleLength : 4))
    pressFeedbackButtons: Qt.LeftButton | Qt.MiddleButton

    onPressed: function(b) {
      if (!root.bar) return
      if (b === Qt.RightButton) root.bar.run("omarchy-launch-or-focus pomo 'uwsm-app -- pomo'")
      else if (b === Qt.MiddleButton) root.bar.run("pomo skip")
      else root.bar.run("pomo toggle")
    }
  }
}
