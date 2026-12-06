.pragma library

// What the bar makes of the state Pomo publishes. Kept apart from the QML so
// Pomo's own tests can run it.

var phases = ["focus", "short_break", "long_break"]

// Longest phase the widget will count, in seconds, and the most of Pomo's
// trouble it will show, in characters.
var longestPhase = 86400
var mostTrouble = 300

function whole(value, least, most, fallback) {
  var number = Math.floor(Number(value))
  if (!isFinite(number)) return fallback
  return Math.min(most, Math.max(least, number))
}

// The timer as Pomo wrote it, or null for anything that isn't one. Only
// numbers, switches, and known phase names are kept, and the one free text,
// what went wrong, is cut short, so nothing from the file reaches the bar as
// an unbounded string. The widget shows that text as plain text.
function parseState(text) {
  var data
  try {
    data = JSON.parse(String(text || ""))
  } catch (e) {
    return null
  }
  if (!data || typeof data !== "object" || Array.isArray(data)) return null
  return {
    phase: phases.indexOf(data.phase) >= 0 ? data.phase : "focus",
    running: data.running === true,
    endsAt: Number(data.endsAt) || 0,
    remaining: whole(data.remaining, 0, longestPhase, 0),
    total: whole(data.total, 0, longestPhase, 0),
    cyclePosition: whole(data.cyclePosition, 1, 99, 1),
    cycleLength: whole(data.cycleLength, 1, 99, 4),
    pid: whole(data.pid, 0, 4194304, 0),
    // A Pomo from before the card says nothing of its switches, and the card
    // leaves out the ones it can't show.
    alarm: typeof data.alarm === "boolean" ? data.alarm : null,
    quiet: typeof data.quiet === "boolean" ? data.quiet : null,
    trouble: typeof data.trouble === "string" ? data.trouble.slice(0, mostTrouble) : ""
  }
}

// Seconds left. A running timer is counted from its end time, so the bar
// keeps time between the moments Pomo writes.
function remaining(timer, now) {
  if (!timer) return 0
  if (!timer.running) return timer.remaining
  return Math.min(longestPhase, Math.max(0, Math.ceil((timer.endsAt - now) / 1000)))
}

// How much of the phase is behind, from 0 to 1.
function progress(timer, now) {
  if (!timer || timer.total <= 0) return 0
  var left = timer.running ? (timer.endsAt - now) / 1000 : timer.remaining
  return Math.min(1, Math.max(0, 1 - left / timer.total))
}

// The key a press stands for, as a lowercase letter or sign. A layout that
// types another script, Cyrillic or Greek, goes by where the key sits on a
// QWERTY board, the way the window's own shortcuts find theirs. A Latin
// layout's extra letters, a German sharp s, stand for nothing.
var qwerty = { 20: "-", 21: "=", 27: "r", 32: "o", 39: "s", 40: "d", 58: "m" }
var lastLatin = 0x24F

function keyName(text, scanCode) {
  var typed = String(text || "")
  if (typed.length !== 1) return ""
  var code = typed.charCodeAt(0)
  if (code > 32 && code < 127) return typed.toLowerCase()
  return code > lastLatin ? (qwerty[scanCode] || "") : ""
}
