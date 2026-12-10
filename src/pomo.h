#pragma once

#include <QQmlApplicationEngine>
#include <QString>
#include <memory>

#include "alarm.h"
#include "control.h"
#include "desktop.h"
#include "github.h"
#include "hooks.h"
#include "quiet.h"
#include "statsmodel.h"
#include "taskmodel.h"
#include "theme.h"
#include "translator.h"

class QQuickWindow;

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
