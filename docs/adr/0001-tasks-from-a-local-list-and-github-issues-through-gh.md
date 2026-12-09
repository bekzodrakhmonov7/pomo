# Tasks come from a local list and from GitHub Issues through gh

Pomo's task list is filled from two sources: tasks made in Pomo itself, and
the open GitHub issues assigned to the user. Pomo reaches GitHub by running
the `gh` command, only once the source is switched on in `pomo.conf`, and
keeps no token of its own; marking an issue done closes it on GitHub. A timer
then never goes on the network for someone who didn't ask it to, and signing
in stays with a tool that already does it.

## Considered options

- **Google Tasks**: wanted at first, then dropped. It needs a sign-in through
  the browser, a key registered in Google Cloud, and a token kept by the
  timer, which is more work than the rest of the task list together.
- **Issues that Pomo only reads**: dropped, because a task should be finished
  in one place, whichever source it came from.
- **Every open issue of the repositories named in `pomo.conf`**: dropped,
  because it needs setting up and brings other people's work into the list.
