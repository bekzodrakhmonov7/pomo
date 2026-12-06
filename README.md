# Pomo

A Pomodoro focus timer for Omarchy. Work in focus sessions, take a short
break after each one and a long break after every fourth, with a desktop
notification and an alarm each time a phase ends. While you focus, other
notifications are silenced. The next phase waits for you to press Space, so a
break never starts while you're away.

![Pomo in a focus session](screenshots/focus.png)

| A break | Shortcuts (`?`) |
| --- | --- |
| ![A short break running](screenshots/break.png) | ![The keyboard shortcuts overlay](screenshots/shortcuts.png) |

Pomo follows the Omarchy theme live, light or dark: its background, text,
and accent come from the theme's own colors, and its corners match the
window rounding. It follows the Omarchy language too.

![Pomo in Tokyo Night, Ristretto, Gruvbox, Nord, Rose Pine, Everforest, Kanagawa, and Flexoki Light](screenshots/themes.png)

Phase lengths start at 25, 5, and 15 minutes; change the current one with
`+` and `-`, and Pomo remembers it in `~/.config/pomo/pomo.conf`.

Closing Pomo loses nothing. Close the window while a phase runs and Pomo
keeps going in the background, still in the bar, and notifies you when the
phase ends; open Pomo again to bring the window back. The timer and your
finished sessions are also saved to `~/.local/state/pomo/timer.json`, so even
after a crash or a reboot Pomo picks up where it was, counting any phase that
ran out in the meantime.

## Quiet focus

While a focus phase runs, Pomo turns on Omarchy's Do Not Disturb, so nothing
pops up until you pause or the phase ends; the bar shows it like any other Do
Not Disturb. Pomo lifts it before it tells you the phase is over, and when it
quits. It only lifts what it turned on: notifications you silenced yourself
stay silenced. `D` switches this off and on, and Pomo remembers.

## The alarm

When a phase runs out, Pomo rings an alarm clock, so you hear it even when
a fullscreen window keeps the notification off the screen. It stops as soon
as you touch the timer. `M` mutes it, and Pomo remembers. A phase that ran
out while the computer was asleep doesn't ring when it wakes.

The sound is `alarm-clock-elapsed` from the desktop's sound theme. To ring
something else, name the file in `~/.config/pomo/pomo.conf`:

```ini
[alarm]
sound=~/Music/gong.oga
```

## In the bar

```sh
pomo widget install
```

puts the running timer in the Omarchy bar, beside the clock.

![The timer in the Omarchy bar](screenshots/bar.png)

It shows the time left with an hourglass during focus and a cup during
breaks, dimmed while paused, and hides when Pomo is closed. Click it for a
card with the timer and its controls, like the bar's Wi-Fi and Bluetooth
panels:

![The card that opens from the timer in the bar](screenshots/card.png)

The card has the window's three buttons and a switch each for quiet focus
and the alarm, and it takes the window's keys: Space, `S`, `R`, `+` and
`-`, `M`, and `D`, with `O` to bring Pomo's window forward. The arrow keys
move between its controls, and Escape closes it. On the timer itself, right
click starts or pauses and middle click skips, without opening the card.

To open the card from the keyboard, bind a key to
`omarchy-shell shell toggle pomo.timer`; with Pomo closed, the same key
opens Pomo. After upgrading Pomo, run `pomo widget install` again, then
`omarchy restart shell`.

Pomo also takes commands from scripts and keybindings while it's open:
`pomo toggle`, `pomo skip`, `pomo reset`, `pomo longer` and `pomo shorter`
for a minute more or less, and `pomo alarm on|off` and `pomo quiet on|off`
for the alarm and quiet focus. It writes its state to
`$XDG_RUNTIME_DIR/pomo/state.json` for anything else that wants to show it.

## Shortcuts

| Key | Action |
| --- | --- |
| Space | Start or pause |
| S | Skip to the next phase |
| R | Restart this phase |
| + / ↑ | One minute longer |
| - / ↓ | One minute shorter |
| Ctrl+Z | Undo a skip, restart, or length change |
| Ctrl+Shift+Z | Redo |
| M | Mute or unmute the alarm |
| D | Silence or allow notifications in focus |
| ? | Show or hide shortcuts |
| Q | Quit |

## Build

```sh
bin/build      # build/pomo
bin/test       # backend, control, theme, and translation tests, offscreen
bin/install    # makepkg -fsi, so Pomo shows up in the app launcher
```

Needs `qmake6`, `make`, and Qt 6 (base, declarative, wayland), plus
`notify-send` for notifications, and `pw-play` and the freedesktop sound
theme for the alarm; all ship with Omarchy.

## License

MIT
