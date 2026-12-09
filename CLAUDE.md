## Agent skills

### Issue tracker

Issues live in this repo's GitHub Issues (`bekzodrakhmonov7/pomo-omarchy`), through the `gh` CLI. See `docs/agents/issue-tracker.md`.

### Triage labels

The five default labels: `needs-triage`, `needs-info`, `ready-for-agent`, `ready-for-human`, `wontfix`. See `docs/agents/triage-labels.md`.

### Domain docs

Single-context: one `GLOSSARY.md` and `docs/adr/` at the repo root. See `docs/agents/domain.md`.

## Working on the code

### Traps

A built Pomo run from the desktop drives the user's own Pomo, a crash is announced on their screen, and a test program started by hand opens windows there. Read `docs/agents/traps.md` before building, testing, or starting Pomo.

### Tests and looks

Which `tests/*_tests.cpp` and which rig of `tests/rig.h` a change belongs in, and how to see the window (`bin/look`) or the bar's card (`bin/look-card`) where there is no display. See `docs/agents/test-rigs.md` before writing a test or checking how something looks.
