import QtQuick
import Quickshell
import Quickshell.Io
import qs.Commons
import qs.Commons as Commons
import qs.Ui
import "Model.js" as Model

// The running Pomo timer, in the bar, and the card that opens from it. Pomo
// writes its state to $XDG_RUNTIME_DIR/pomo/state.json whenever it changes,
// and tells the widget to read it again; the widget counts down to the end
// time itself, so the file isn't rewritten every second. It hides when Pomo
// isn't open, and then costs nothing. A phase that ran out and waits to be
// started lights up rather than dims.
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
  // A phase ran out, and the next one waits for its user, for this long.
  readonly property int waited: live ? Model.waited(timer, now) : 0
  // Not from waited, which turns every second: the seconds timer below runs
  // on this and sets the time itself.
  readonly property bool waiting: live && !timer.running && timer.waitingSince > 0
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
    // The pattern is anchored: a bare word would also match a terminal
    // sitting in ~/Work/pomo or a browser tab that mentions it.
    if (bar) bar.run("omarchy-launch-or-focus '^pomo$' 'uwsm-app -- pomo'")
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

  // Pomo says when its state changed (refresh, below), so nothing is read
  // while Pomo is closed. While one is believed open, a slow look checks
  // that it still is: a Pomo that was killed says nothing on its way out.
  Timer {
    interval: 5000
    running: root.timer !== null
    repeat: true
    onTriggered: {
      stateFile.reload()
      if (processFile.path !== "") processFile.reload()
    }
  }

  // Turns the seconds as they turn, while there is something to count: the
  // time left, or how long a phase has waited. A paused Pomo costs nothing.
  Timer {
    id: seconds
    interval: 1000
    running: root.running || root.waiting
    repeat: false
    onRunningChanged: if (running) root.now = Date.now()
    onTriggered: {
      root.now = Date.now()
      interval = Model.untilNextSecond(root.timer, root.now)
      restart()
    }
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
    dimmed: !root.running && !root.waiting
    active: root.waiting
    horizontalMargin: 8.75
    verticalPadding: 8.75
    tooltipText: root.strings.t(root.running ? "tooltip.running" : root.waiting ? "tooltip.waiting" : "tooltip.paused")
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
