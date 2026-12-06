import QtQuick
import Quickshell
import Quickshell.Io
import qs.Commons
import qs.Commons as Commons
import qs.Ui
import "Model.js" as Model

// The running Pomo timer, in the bar, and the card that opens from it. Pomo
// writes its state to $XDG_RUNTIME_DIR/pomo/state.json whenever it changes;
// the widget counts down to the end time itself, so the file isn't rewritten
// every second. It hides when Pomo isn't open.
//
// Left click opens the card, right click starts or pauses, middle click skips.
Panel {
  id: root
  moduleName: "pomo.timer"
  ipcTarget: "pomo.timer"
  // The widget answers its target itself, to add refresh to open and close.
  manageIpc: false

  // A property as well as an id, so the card reads the same catalog.
  Commons.Translations { id: catalog; directory: Qt.resolvedUrl("i18n") }
  readonly property var strings: catalog

  // A property rather than a constant, so a look at the widget can point it
  // at a state file of its own.
  property string statePath: (Quickshell.env("XDG_RUNTIME_DIR") || "/tmp") + "/pomo/state.json"

  property var timer: null
  property real now: Date.now()

  // A Pomo that was killed or crashed can't remove its file, so the widget
  // also checks that the process that wrote it is still there.
  property bool alive: false
  readonly property bool live: timer !== null && alive

  readonly property bool vertical: bar ? bar.vertical : false
  // Only a live Pomo counts as running, so a file a killed one left behind
  // keeps nothing ticking.
  readonly property bool running: live && timer.running
  readonly property bool onBreak: timer !== null && timer.phase !== "focus"
  readonly property int remaining: Model.remaining(timer, now)
  readonly property real progress: Model.progress(timer, now)
  readonly property string phaseName: {
    if (!timer) return ""
    if (timer.phase === "short_break") return strings.t("phase.shortBreak")
    if (timer.phase === "long_break") return strings.t("phase.longBreak")
    return strings.t("phase.focus")
  }
  // An hourglass for focus, a cup for a break.
  readonly property string glyph: onBreak ? "" : ""

  function clock(seconds) {
    var m = Math.floor(seconds / 60), s = seconds % 60
    return I18n.formatNumber(m) + ":" + (s < 10 ? I18n.formatNumber(0) : "") + I18n.formatNumber(s)
  }

  // One of Pomo's own commands, by name. Nothing read from the state file
  // ever goes into one.
  function send(command) {
    if (bar) bar.run("pomo " + command)
  }

  // Brings Pomo's window forward, starting Pomo when it isn't running.
  function launch() {
    if (bar) bar.run("omarchy-launch-or-focus pomo 'uwsm-app -- pomo'")
  }

  // The bar and the shell's hotkeys open and close the card through these.
  // Summoned with no Pomo running there is no timer to show, so that opens
  // Pomo instead.
  function open() {
    if (!root.live) {
      root.launch()
      return
    }
    root.now = Date.now()
    root.controller.show()
  }

  function close() {
    root.controller.hide()
  }

  function toggle() {
    if (root.opened) root.close()
    else root.open()
  }

  function refresh() {
    stateFile.reload()
  }

  onLiveChanged: if (!live) close()

  // The label fills more of its slot than an icon would, so the mark under
  // an open card takes the label's width.
  readonly property real openPanelIndicatorWidth: button.labelWidth

  visible: live
  implicitWidth: visible ? button.implicitWidth : 0
  implicitHeight: visible ? button.implicitHeight : 0

  FileView {
    id: stateFile
    path: root.statePath
    watchChanges: true
    printErrors: false
    onFileChanged: reload()
    onLoaded: {
      root.timer = Model.parseState(text())
      root.now = Date.now()
    }
    onLoadFailed: root.timer = null
  }

  FileView {
    id: processFile
    path: root.timer && root.timer.pid > 0 ? "/proc/" + root.timer.pid + "/comm" : ""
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

    function open(): void { root.open() }
    function close(): void { root.close() }
    function show(): void { root.open() }
    function hide(): void { root.close() }
    function toggle(): void { root.toggle() }
    function refresh(): void { root.refresh() }
  }

  WidgetButton {
    id: button
    anchors.fill: parent
    bar: root.bar
    // A vertical bar has room for the minutes only.
    text: root.vertical
      ? I18n.formatNumber(Math.ceil(root.remaining / 60))
      : root.glyph + "  " + root.clock(root.remaining)
    dimmed: !root.running
    horizontalMargin: 8.75
    verticalPadding: 8.75
    tooltipText: root.strings.t(root.running ? "tooltip.running" : "tooltip.paused")
      .arg(root.phaseName)
      .arg(I18n.formatNumber(root.timer ? root.timer.cyclePosition : 1))
      .arg(I18n.formatNumber(root.timer ? root.timer.cycleLength : 4))
    // The card opening is the answer to a left click; the other two change
    // the timer, so the label gives under them.
    pressFeedbackButtons: Qt.RightButton | Qt.MiddleButton

    onPressed: function(b) {
      if (b === Qt.RightButton) root.send("toggle")
      else if (b === Qt.MiddleButton) root.send("skip")
      else root.toggle()
    }
  }

  KeyboardPanel {
    id: panel
    anchorItem: button
    owner: root
    bar: root.bar
    open: root.opened
    focusTarget: panel.loadedContent
    contentWidth: panel.fittedContentWidth(Style.space(380))
    contentHeight: panel.fittedContentHeight(panel.loadedContentHeight)

    content: Card {
      pomo: root
    }
  }
}
