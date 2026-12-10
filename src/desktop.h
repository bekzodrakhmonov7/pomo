#pragma once

#include <QString>

// What a Pomo is told of the desktop it runs on: the files and folders it
// follows and keeps its own in, the programs it runs, and what it stays away
// from. The app takes one from ofThisComputer() for the desktop, or from
// forALook() for a look, which has files of its own and runs nothing that
// acts on the desktop.
//
// A field left alone is what the desktop has: an empty path is the desktop's
// own file or folder, or the program found on the PATH, and the GitHub source
// goes online once pomo.conf switches it on. The exceptions are the alarm's
// player and display, the shell, the hooks' runner and folder, hyprctl and
// Hyprland's event socket: left alone, the alarm rings and shows nothing,
// quiet focus silences nothing, no bar is refreshed, no hook hears the timer
// and no Hyprland is asked, so ofThisComputer() names them.
struct Desktop {
    // The file Omarchy keeps its language in, and the folder of its current
    // theme.
    QString languageFile;
    QString themeDirectory;
    // The folder of the lock, the control socket and the state file the bar
    // reads.
    QString runtimeDirectory;
    // The program the alarm rings with, and the on-screen display it shows
    // itself on while it is off.
    QString alarmPlayer;
    QString alarmDisplay;
    // The shell quiet focus asks for Do Not Disturb and Control tells of a
    // new state, so that the bar is refreshed, and gh.
    QString shell;
    QString gh;
    // The program that runs the user's hooks, and the folder they keep them
    // in, which has to hold a pomo hook for the program to be started.
    QString hookRunner;
    QString hooksDirectory;
    // hyprctl, which the theme asks for Hyprland's rounding, and the path of
    // Hyprland's event socket, which tells the theme when to ask again.
    QString hyprctl;
    QString hyprlandEvents;
    // Whether the GitHub source stays offline, whatever pomo.conf says.
    bool githubOffline = false;

    // The one list of the desktop's programs that a Pomo runs, by their names
    // on the PATH: gh, the Omarchy shell, the alarm's two players and its
    // on-screen display, the hooks' runner, the two senders of a
    // notification, and hyprctl. One with no field above is found by the part
    // that runs it, as one whose field is left alone is. In every test
    // program the tests' guard puts a stand-in for each first on the PATH.
    static constexpr const char *programs[] = {"gh", "omarchy-shell", "pw-play", "paplay", "omarchy-osd",
                                               "omarchy-hook", "omarchy-notification-send", "notify-send",
                                               "hyprctl"};

    // The desktop the app runs on. pw-play, or paplay where there is no
    // pw-play, and omarchy-osd are named, so that the alarm rings, or shows
    // itself while it is off. omarchy-shell is named, so that quiet focus
    // silences notifications and the bar is refreshed. omarchy-hook and
    // Omarchy's hooks folder are named, so that the user's hooks hear the
    // timer, and in a Hyprland session, as Hyprland's instance variable says,
    // hyprctl and the event socket are named, so that the corners follow
    // Hyprland's rounding. The rest is left alone.
    static Desktop ofThisComputer();
    // A look's: its runtime folder is in the look's files, and it runs no gh,
    // no shell, no hooks and nothing of the alarm's, so its quiet focus holds
    // Do Not Disturb only as the note in its files says. Its language and
    // theme are the desktop's own, and so is Hyprland's rounding: it has the
    // hyprctl and the event socket that ofThisComputer() names.
    static Desktop forALook(const QString &files);
};
