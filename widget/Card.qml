import QtQuick
import qs.Commons
import qs.Commons as Commons
import qs.Ui
import "Model.js" as Model

// The card that opens from the timer in the bar: a small Pomo. The time left
// and the current task's name over a rail that fills as the phase passes, the
// window's three buttons, and a switch each for quiet focus and the alarm. It
// takes the window's keys as well: Space, S, R, + and -, M and D; O opens the
// window itself. Of tasks it shows the current one's name and no more: no
// list, and no way to pick one.
//
// It draws no window of its own, so it can be looked at without a bar.
FocusScope {
  id: card

  // The widget: the timer as Pomo last wrote it, and the commands that drive
  // it (BarWidget.qml).
  required property var pomo

  readonly property var timer: pomo.timer
  readonly property color foreground: Commons.Color.popups.text
  readonly property string fontFamily: Style.font.family

  // A Pomo from before the card publishes neither switch and knows none of
  // the newer commands, so the card keeps to what that Pomo can do.
  readonly property bool current: !!timer && timer.quiet !== null && timer.alarm !== null
  // Whether the Pomo behind the card and the widget belong together.
  readonly property string staleness: Model.staleness(timer)

  // One cursor for the keyboard and the pointer: whatever either last
  // reached is what Enter acts on. It starts on the main button,
  // unlit until an arrow key or the pointer moves it.
  readonly property var actionKeys: ["reset", "toggle", "skip"]
  readonly property var rows: current ? ["actions", "quiet", "alarm", "open"] : ["actions", "open"]
  property bool cursorActive: false
  property string cursorRow: "actions"
  property int actionIndex: 1

  implicitHeight: column.implicitHeight
  anchors.fill: parent

  function pointAt(row, index) {
    cursorActive = true
    cursorRow = row
    if (row === "actions") actionIndex = index
  }

  function moveCursor(dx, dy) {
    if (!cursorActive) {
      cursorActive = true
    } else if (dy !== 0) {
      var at = Math.max(0, rows.indexOf(cursorRow))
      cursorRow = rows[Math.min(rows.length - 1, Math.max(0, at + dy))]
    } else if (cursorRow === "actions") {
      actionIndex = Math.min(actionKeys.length - 1, Math.max(0, actionIndex + dx))
    }
  }

  function act(key) {
    if (key === "open") {
      pomo.launch()
      pomo.close()
    } else if (key === "toggle" || key === "skip" || key === "reset") {
      pomo.send(key)
    } else if (!current) {
      return
    } else if (key === "quiet" || key === "alarm") {
      pomo.send(key + (timer[key] ? " off" : " on"))
    } else if (key === "longer" || key === "shorter") {
      pomo.send(key)
    }
  }

  function actionIcon(key) {
    if (key === "reset") return "\u{F0709}"
    if (key === "skip") return "\u{F04AD}"
    return pomo.running ? "\u{F03E4}" : "\u{F040A}"
  }

  function actionText(key) {
    if (key === "reset") return pomo.strings.t("card.reset")
    if (key === "skip") return pomo.strings.t("card.skip")
    if (pomo.running) return pomo.strings.t("card.pause")
    return pomo.strings.t(pomo.progress > 0 ? "card.resume" : "card.start")
  }

  function actionHint(key) {
    if (key === "reset") return pomo.strings.t("card.resetHint")
    if (key === "skip") return pomo.strings.t("card.skipHint")
    return pomo.strings.t("card.toggleHint")
  }

  // The card is kept between openings, so each one starts over.
  Connections {
    target: card.pomo
    function onOpenedChanged() {
      if (!card.pomo.opened) return
      card.cursorActive = false
      card.cursorRow = "actions"
      card.actionIndex = 1
    }
  }

  // The window's letters and signs. The catcher below has had its turn at
  // the arrows, Space, Enter, Tab, and Escape by the time a key gets here.
  Keys.onPressed: function(event) {
    // Ctrl+Z takes back a stray skip or restart, as it does in the window.
    if (event.key === Qt.Key_Z && (event.modifiers & Qt.ControlModifier) && card.current) {
      if (!event.isAutoRepeat) pomo.send((event.modifiers & Qt.ShiftModifier) ? "redo" : "undo")
      event.accepted = true
      return
    }
    if (event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)) return
    var action = ({ "s": "skip", "r": "reset", "+": "longer", "=": "longer", "-": "shorter",
                    "m": "alarm", "d": "quiet", "o": "open" })[Model.keyName(event.text, event.nativeScanCode)]
    if (!action) return
    // A held key repeats; only a minute more or less is meant to.
    if (event.isAutoRepeat && action !== "longer" && action !== "shorter") {
      event.accepted = true
      return
    }
    card.act(action)
    event.accepted = true
  }

  PanelKeyCatcher {
    anchors.fill: parent
    focus: true
    onMoveRequested: function(dx, dy) { card.moveCursor(dx, dy) }
    // Space starts or pauses wherever the cursor rests, as it does in the
    // window; Enter is what presses the control under the cursor. The catcher
    // announces a Return just before the activation it shares with Space.
    property bool returned: false
    onReturnRequested: returned = true
    onActivateRequested: {
      var entered = returned
      returned = false
      if (!entered) card.act("toggle")
      else card.act(card.cursorRow === "actions" ? card.actionKeys[card.actionIndex] : card.cursorRow)
    }
    onCloseRequested: card.pomo.close()
    onTabRequested: function(direction) { card.pomo.switchPanel(direction) }

    Column {
      id: column
      width: parent.width
      spacing: Style.space(14)

      PanelHero {
        foreground: card.foreground
        fontFamily: card.fontFamily
        title: card.pomo.phaseName
        meta: card.pomo.waiting
          ? card.pomo.strings.t("card.waiting").arg(card.pomo.clock(card.pomo.waited))
          : card.pomo.strings.t(card.pomo.running ? "card.session" : "card.sessionPaused")
              .arg(I18n.formatNumber(card.timer ? card.timer.cyclePosition : 1))
              .arg(I18n.formatNumber(card.timer ? card.timer.cycleLength : 4))
        iconOpacity: card.pomo.running || card.pomo.waiting ? 1 : 0.5

        iconComponent: Text {
          textFormat: Text.PlainText
          text: card.pomo.glyph
          color: card.foreground
          font.family: card.fontFamily
          font.pixelSize: Style.font.display
        }

        trailingControl: Text {
          textFormat: Text.PlainText
          text: card.pomo.clock(card.pomo.remaining)
          color: card.foreground
          font.family: card.fontFamily
          font.pixelSize: Style.font.displayLarge
          font.bold: true
        }
      }

      // What the timer is running for: the current task's name, on one line
      // however long it is. With no current task the line isn't there, and
      // takes no room.
      Text {
        visible: text !== ""
        width: parent.width
        textFormat: Text.PlainText
        text: card.timer ? card.timer.task : ""
        color: card.foreground
        font.family: card.fontFamily
        font.pixelSize: Style.font.body
        maximumLineCount: 1
        elide: Text.ElideRight
      }

      // The phase so far. Anchored rather than placed, so it fills from the
      // right in a right-to-left language.
      Rectangle {
        width: parent.width
        height: Style.space(6)
        radius: Style.cornerRadius > 0 ? height / 2 : 0
        color: Qt.rgba(card.foreground.r, card.foreground.g, card.foreground.b, 0.12)

        Rectangle {
          anchors.left: parent.left
          width: Math.round(parent.width * card.pomo.progress)
          height: parent.height
          radius: parent.radius
          color: Style.selectedStateColor(card.foreground, Commons.Color.accent)
          opacity: card.pomo.running ? 1 : 0.5

          Behavior on width { NumberAnimation { duration: Style.duration(160); easing.type: Easing.OutCubic } }
        }
      }

      Row {
        id: actions
        width: parent.width
        spacing: Style.space(6)

        readonly property real cellWidth: (width - spacing * (card.actionKeys.length - 1)) / card.actionKeys.length

        Repeater {
          model: card.actionKeys

          Button {
            required property string modelData
            required property int index
            width: actions.cellWidth
            iconText: card.actionIcon(modelData)
            iconSize: Style.font.title
            text: card.actionText(modelData)
            tooltipText: card.actionHint(modelData)
            fontSize: Style.font.bodySmall
            foreground: card.foreground
            fontFamily: card.fontFamily
            verticalPadding: Style.spacing.controlPaddingY + Style.space(2)
            bordered: true
            active: modelData === "toggle"
            hasCursor: card.cursorActive && card.cursorRow === "actions" && card.actionIndex === index
            onClicked: card.act(modelData)
            onHovered: function(isHovered) { if (isHovered) card.pointAt("actions", index) }
          }
        }
      }

      PanelSeparator {
        visible: card.current
        foreground: card.foreground
      }

      Column {
        visible: card.current
        width: parent.width
        spacing: Style.space(8)

        SwitchRow {
          row: "quiet"
          text: card.pomo.strings.t("card.quiet")
          checked: card.current && card.timer.quiet
        }

        SwitchRow {
          row: "alarm"
          text: card.pomo.strings.t("card.alarm")
          checked: card.current && card.timer.alarm
        }
      }

      // Whatever Pomo couldn't do, in its own words, and before that
      // whether this Pomo and this widget belong together at all.
      Text {
        visible: text !== ""
        width: parent.width
        textFormat: Text.PlainText
        text: [card.staleness === "outdated" ? card.pomo.strings.t("card.outdated")
               : card.staleness === "mismatch" ? card.pomo.strings.t("card.mismatch") : "",
               card.timer ? card.timer.trouble : ""].filter(function(line) { return line !== "" }).join("\n")
        color: Commons.Color.urgent
        font.family: card.fontFamily
        font.pixelSize: Style.font.caption
        wrapMode: Text.WordWrap
        maximumLineCount: 6
        elide: Text.ElideRight
      }

      PanelSeparator {
        foreground: card.foreground
      }

      Button {
        width: parent.width
        leftAlign: true
        iconText: "\u{F03CC}"
        text: card.pomo.strings.t("card.open")
        tooltipText: card.pomo.strings.t("card.openHint")
        foreground: card.foreground
        fontFamily: card.fontFamily
        hasCursor: card.cursorActive && card.cursorRow === "open"
        onClicked: card.act("open")
        onHovered: function(isHovered) { if (isHovered) card.pointAt("open", 0) }
      }
    }
  }

  // A setting and its switch. The whole row takes the click, and the cursor.
  component SwitchRow: Item {
    id: switchRow

    property string row: ""
    property string text: ""
    property bool checked: false

    width: parent ? parent.width : 0
    implicitHeight: Math.max(label.implicitHeight, toggle.implicitHeight)

    Text {
      id: label
      textFormat: Text.PlainText
      anchors.left: parent.left
      anchors.right: toggle.left
      anchors.rightMargin: Style.space(8)
      anchors.verticalCenter: parent.verticalCenter
      text: switchRow.text
      color: card.foreground
      font.family: card.fontFamily
      font.pixelSize: Style.font.body
      // A language that needs more room than the row has takes a second line.
      wrapMode: Text.WordWrap
      maximumLineCount: 2
      elide: Text.ElideRight
    }

    ToggleSwitch {
      id: toggle
      anchors.right: parent.right
      anchors.verticalCenter: parent.verticalCenter
      checked: switchRow.checked
      interactive: false
      cursorRing: true
      trackHeight: Math.round(label.font.pixelSize * 1.3)
      cursorPad: Style.space(3)
      hasCursor: card.cursorActive && card.cursorRow === switchRow.row
      foreground: card.foreground
    }

    MouseArea {
      anchors.fill: parent
      hoverEnabled: true
      cursorShape: Qt.PointingHandCursor
      onContainsMouseChanged: if (containsMouse) card.pointAt(switchRow.row, 0)
      onClicked: card.act(switchRow.row)
    }
  }
}
