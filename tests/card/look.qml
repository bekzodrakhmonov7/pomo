import QtQuick
import QtQuick.Window
import qs.Commons
import qs.Commons as Commons
import "../../widget" as Widget
import "../../widget/Model.js" as Model

// Draws the bar's card, widget/Card.qml, where there is no bar and no shell,
// and saves a picture of it for each state it is given. The shell's modules
// are the stand-ins in qs/ beside this file, so a picture shows what the card
// says and how it lays that out, in the shell's sizes but not its looks.
// bin/look-card runs it, and docs/agents/test-rigs.md says what it is for.
Window {
  id: look
  width: frame.width
  height: 800
  visible: true
  color: Commons.Color.background

  // What bin/look-card passes after "--": the folder for the pictures, the
  // language, and the state files to draw in place of the states below.
  readonly property var given: Qt.application.arguments.slice(Qt.application.arguments.indexOf("--") + 1)
  readonly property string folder: given[0]
  readonly property string language: given[1]

  function read(url) {
    var request = new XMLHttpRequest()
    request.open("GET", url, false)
    request.send()
    return request.responseText
  }

  function catalog(language) {
    try {
      return JSON.parse(read(Qt.resolvedUrl("../../widget/i18n/" + language + ".json")))
    } catch (e) {
      console.warn("look-card: no catalog for " + language)
      return ({})
    }
  }

  // What Pomo publishes (Control::publish in src/control.cpp), with these
  // changes. The state.json of a Pomo that is open shows the same keys.
  readonly property real written: 1800000000000
  function published(changes) {
    var state = { phase: "focus", running: true, remaining: 937, total: 1500, completed: 1,
                  cyclePosition: 2, cycleLength: 4, pid: 1, version: Model.version, waitingSince: 0,
                  outdated: false, task: "", alarm: true, quiet: false, silenced: false, trouble: "" }
    for (var key in changes) {
      if (changes[key] === undefined) delete state[key]
      else state[key] = changes[key]
    }
    state.endsAt = state.running ? written + state.remaining * 1000 : 0
    return JSON.stringify(state)
  }

  // One state for each thing the card can say. cursor is the row the cursor
  // is lit on, as after an arrow key.
  readonly property var states: [
    { name: "running", text: published({ task: "Lecture 3: inverses", quiet: true }) },
    { name: "paused", text: published({ running: false }) },
    { name: "waiting", text: published({ phase: "short_break", running: false, remaining: 300, total: 300,
                                         waitingSince: written }) },
    { name: "long-task", text: published({ phase: "long_break", remaining: 840, total: 900,
        task: "Read chapter 7 of the linear algebra book and work every exercise at its end, the starred ones as well" }) },
    { name: "cursor", text: published({ task: "Problem set 2" }), cursor: "quiet" },
    { name: "trouble", text: published({ running: false, remaining: 1500, version: "0.1.0",
        trouble: "The alarm could not be played: no sound was found in ~/.config/pomo/alarm" }) },
    // A Pomo from before the card: no switches, no version, no task.
    { name: "old-pomo", text: published({ alarm: undefined, quiet: undefined, silenced: undefined,
                                          version: undefined, task: undefined, trouble: undefined }) }
  ]

  // The widget as the card knows it: what BarWidget.qml makes of the state,
  // which is repeated here, since that file needs the shell to load.
  QtObject {
    id: widget

    property var timer: null
    property real now: 0
    property bool opened: true

    readonly property bool running: timer !== null && timer.running
    readonly property bool onBreak: timer !== null && timer.phase !== "focus"
    readonly property int waited: Model.waited(timer, now)
    readonly property bool waiting: timer !== null && !timer.running && timer.waitingSince > 0
    readonly property int remaining: Model.remaining(timer, now)
    readonly property real progress: Model.progress(timer, now)
    readonly property string phaseName: {
      if (!timer) return ""
      if (timer.phase === "short_break") return strings.t("phase.shortBreak")
      if (timer.phase === "long_break") return strings.t("phase.longBreak")
      return strings.t("phase.focus")
    }
    readonly property string glyph: onBreak ? "" : ""

    // The language's catalog over the English one, as the shell lays them.
    readonly property var strings: QtObject {
      readonly property var english: look.catalog("en")
      readonly property var words: look.language === "en" ? english : look.catalog(look.language)
      function t(key) { return words[key] || english[key] || key }
    }

    function clock(seconds) {
      var m = Math.floor(seconds / 60), s = seconds % 60
      return I18n.formatNumber(m) + ":" + (s < 10 ? I18n.formatNumber(0) : "") + I18n.formatNumber(s)
    }

    // The card's commands go nowhere: nothing here can reach a Pomo.
    function send(command) {}
    function launch() {}
    function close() {}
    function switchPanel(direction) {}
  }

  Rectangle {
    id: frame
    width: Style.space(380) + 2 * Style.space(16)
    height: card.implicitHeight + 2 * Style.space(16)
    color: Commons.Color.background

    // As wide as the bar opens the card.
    Item {
      x: Style.space(16)
      y: Style.space(16)
      width: Style.space(380)
      height: card.implicitHeight

      Widget.Card {
        id: card
        pomo: widget
      }
    }
  }

  // The states to draw: the files that were named, or the ones above.
  readonly property var steps: {
    if (given.length <= 2) return states
    var named = []
    for (var i = 2; i < given.length; ++i) {
      var file = given[i].slice(given[i].lastIndexOf("/") + 1)
      named.push({ name: file.replace(/\.[^.]*$/, ""), text: read(Qt.resolvedUrl(given[i])) })
    }
    return named
  }
  property int at: -1
  property bool failed: false

  function next() {
    at += 1
    if (at >= steps.length) {
      Qt.exit(failed ? 1 : 0)
      return
    }
    var step = steps[at]
    var timer = Model.parseState(step.text)
    // The bar shows no card for a file it can't read as a state.
    if (timer === null) {
      console.warn("look-card: " + step.name + " is not a state Pomo published")
      failed = true
      Qt.callLater(next)
      return
    }
    // The card is seen at the moment Pomo wrote the state, with all of the
    // time the state says is left, or a minute and a half into a wait.
    widget.timer = timer
    widget.now = timer.running ? timer.endsAt - timer.remaining * 1000
               : timer.waitingSince > 0 ? timer.waitingSince + 90000 : 0
    card.cursorActive = false
    if (step.cursor) card.pointAt(step.cursor, 0)
    settle.restart()
  }

  Timer {
    id: settle
    interval: 100
    onTriggered: frame.grabToImage(function(picture) {
      var step = look.steps[look.at]
      var path = look.folder + "/" + step.name + ".png"
      if (picture.saveToFile(path)) {
        console.log(path)
      } else {
        console.warn("look-card: could not save " + path)
        look.failed = true
      }
      look.next()
    })
  }

  Component.onCompleted: next()
}
