#pragma once

#include <QQmlApplicationEngine>
#include <QString>
#include <memory>

#include "alarm.h"
#include "control.h"
#include "github.h"
#include "hooks.h"
#include "quiet.h"
#include "statsmodel.h"
#include "taskmodel.h"
#include "theme.h"
#include "translator.h"

class QQuickWindow;

// What a Pomo is told of the desktop it runs on: the files and folders it
// follows and keeps its own in, the programs it runs, and what it stays away
// from. The app fills one for the desktop, or for a look, which has files of
// its own and runs nothing of the desktop's.
//
// A field left alone is what the desktop has: an empty path is the desktop's
// own file or folder, or the program found on the PATH, the user's hooks
// hear the timer, and the GitHub source goes online once pomo.conf switches
// it on. The one exception is the shell that refreshes the bar: left alone,
// it refreshes no bar, so the app finds omarchy-shell for the desktop itself.
struct Desktop {
    // The file Omarchy keeps its language in, and the folder of its current
    // theme.
    QString languageFile;
    QString themeDirectory;
    // The folder of the lock, the control socket and the state file the bar
    // reads.
    QString runtimeDirectory;
    // The program the alarm rings with, the shell quiet focus asks for Do Not
    // Disturb, the shell Control tells of a new state so that the bar is
    // refreshed, and gh.
    QString alarmPlayer;
    QString quietShell;
    QString controlShell;
    QString gh;
    // Whether the GitHub source stays offline, whatever pomo.conf says, and
    // whether the user's hooks hear what the timer does.
    bool githubOffline = false;
    bool hooks = true;
};

// One Pomo: the parts its window reads, made on a timer in one order and
// linked to each other, the names the window reads them by, and the window.
//
// Whoever makes one makes the timer and claims the lock, and hands both over
// with the desktop the Pomo runs on. The order is the app's to keep: it
// claims the lock before it makes the timer, as Control::claim says, and the
// smoke script's lines on two Pomos started in the same moment guard that.
// The window tests' rig makes its timer first. The window is loaded in a
// second step, by load(): whoever wants what the QML warns about connects to
// the engine in between.
class Pomo {
    // The translator, installed in the application the moment it is made,
    // before the other parts: what they translate as they are made, such as
    // the troubles Control publishes for the bar, is in the Omarchy language.
    // The timer is made before it, and translates nothing as it is made.
    struct InstalledTranslator : Translator {
        explicit InstalledTranslator(const QString &languageFile);
    };

public:
    Pomo(Backend *backend, std::unique_ptr<QLockFile> lock, const Desktop &desktop);

    // Loads the window, out of sight when asked, and has Control's show bring
    // it forward. Null when Main.qml doesn't load.
    QQuickWindow *load(bool hidden = false);

    // The parts, in the order they are made: C++ makes them in the order they
    // are declared here, and destroys them the other way round, the engine
    // and its window first.
    InstalledTranslator translator;
    Theme theme;
    Control control;
    Alarm alarm;
    Quiet quiet;
    // Only where the desktop has hooks.
    std::unique_ptr<Hooks> hooks;
    // The task list, a row for each task, for the window to show.
    TaskModel tasks;
    // And the stats, for its stats view.
    StatsModel stats;
    GitHub github;
    QQmlApplicationEngine engine;
};
