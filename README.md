# Pomo

A Pomodoro focus timer for Omarchy. Work in focus sessions, take a short
break after each one and a long break after every fourth, with a desktop
notification each time a phase ends. The next phase waits for you to press
Space, so a break never starts while you're away.

![Pomo](screenshot.png)

Pomo follows the Omarchy theme accent, window rounding, and language live.
Phase lengths start at 25, 5, and 15 minutes; change the current one with
`+` and `-`, and Pomo remembers it in `~/.config/pomo/pomo.conf`.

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
| ? | Show or hide shortcuts |
| Q | Quit |

## Build

```sh
bin/build      # build/pomo
bin/test       # backend, theme, and translation tests, offscreen
bin/install    # makepkg -fsi, so Pomo shows up in the app launcher
```

Needs `qmake6`, `make`, and Qt 6 (base, declarative, wayland), plus
`notify-send` for notifications; all ship with Omarchy.

## License

MIT
