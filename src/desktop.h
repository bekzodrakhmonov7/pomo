#pragma once

#include <QString>

#include "backend.h"

// What a Pomo is told of the desktop it runs on: the files and folders it
// follows and keeps its own in, and the programs it runs. The app takes one
// from ofThisComputer() for the desktop, or from forALook() for a look, which
// has files of its own and runs nothing that acts on the desktop, and hands
// the timer its notifier() and dismisser().
//
// A file or folder left alone is what the desktop has: an empty path is the
// desktop's own language file, theme folder or runtime folder. A program
// left alone is none, for every part: the part runs nothing and reports
// nothing. The programs are the alarm's player and display, the shell, gh,
// the hooks' runner and folder, the notification sender, hyprctl and
// Hyprland's event socket: left alone, the alarm rings and shows nothing,
// quiet focus silences nothing, no bar is refreshed and no notification taken
// down, the GitHub source stays offline, no hook hears the timer, the timer
// sends no notification, and no Hyprland is asked. No part looks a program
// up on the PATH by itself: ofThisComputer() is the one place the desktop's
// programs are found.
//
// A new program is a field here, which whoever makes its part hands it
// (Pomo, or the app for the timer's); its name in programs, which gives it a
// stand-in of the tests' guard; its bare name in ofThisComputer(), as a
// constant that listed() takes from programs, which doesn't compile for a
// name the list doesn't hold; its line in fields() of desktop_tests, without
// which the tests that compare a whole description don't see it; nothing in
// forALook(), so that a look runs it only once someone decides it should; a
// line in the smoke script, which shows that the built Pomo runs it, unless
// it is named only where another is missing, as paplay and notify-send are,
// whose choice desktop_tests shows instead; and a stand-in of a test's own
// where a test needs it run, in the Window rig's Desktop if a window test
// does.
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
    // The program the timer sends its notifications through: Omarchy's
    // sender, or notify-send.
    QString notificationSender;
    // hyprctl, which the theme asks for Hyprland's rounding, and the path of
    // Hyprland's event socket, which tells the theme when to ask again.
    QString hyprctl;
    QString hyprlandEvents;

    // The one list of the desktop's programs that a Pomo runs, by their names
    // on the PATH: gh, the Omarchy shell, the alarm's two players and its
    // on-screen display, the hooks' runner, the two senders of a
    // notification, and hyprctl. ofThisComputer() takes every name it gives
    // from here, and in every test program the tests' guard puts a stand-in
    // for each first on the PATH, so the two can't drift apart.
    static constexpr const char *programs[] = {"gh", "omarchy-shell", "pw-play", "paplay", "omarchy-osd",
                                               "omarchy-hook", "omarchy-notification-send", "notify-send",
                                               "hyprctl"};

    // The desktop the app runs on. pw-play, or paplay where there is no
    // pw-play, and omarchy-osd are named, so that the alarm rings, or shows
    // itself while it is off. omarchy-shell is named, so that quiet focus
    // silences notifications, the bar is refreshed and a notification that
    // was answered is taken down. gh is named, so that the GitHub source
    // reaches GitHub once pomo.conf switches it on. omarchy-hook and
    // Omarchy's hooks folder are named, so that the user's hooks hear the
    // timer. Omarchy's notification sender, or notify-send where there is
    // none, is named, so that the end of a phase is told in a notification.
    // In a Hyprland session, as Hyprland's instance variable says, hyprctl
    // and the event socket are named, so that the corners follow Hyprland's
    // rounding. The rest is left alone.
    static Desktop ofThisComputer();
    // A look's: its runtime folder is in the look's files, and it runs no gh,
    // no shell, no hooks, nothing of the alarm's and no notification sender.
    // So its GitHub source shows the issues its files hold, asks for no
    // others and closes none, its quiet focus holds Do Not Disturb only as
    // the note in its files says, and its timer has no notifier and no
    // dismisser. Its language and theme are the desktop's own, and so is
    // Hyprland's rounding: it has the hyprctl and the event socket that
    // ofThisComputer() names.
    static Desktop forALook(const QString &files);

    // The timer's notifier, which sends the notification at the end of a
    // phase through the sender named here: Omarchy's, which keeps it on the
    // screen until it is answered, with a button that starts the next phase,
    // or notify-send's plain one, told apart by the program's name. It says
    // whether the sender could be started. None where no sender is named.
    Backend::Notifier notifier() const;
    // The timer's dismisser, which takes a notification down once its phase
    // has been answered: the shell is asked to dismiss it by its title. None
    // where no shell is named.
    Backend::Dismisser dismisser() const;
};
