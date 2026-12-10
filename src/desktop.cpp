#include "desktop.h"

#include <QStandardPaths>

Desktop Desktop::ofThisComputer() {
    Desktop desktop;
    // The one field the desktop fills in: left alone, it refreshes no bar.
    desktop.controlShell = QStandardPaths::findExecutable("omarchy-shell");
    return desktop;
}

Desktop Desktop::forALook(const QString &files) {
    Desktop desktop;
    desktop.runtimeDirectory = files + "/run";
    // A look is silent and leaves Do Not Disturb alone: `true` stands in for
    // the sound player and for the shell.
    desktop.alarmPlayer = "true";
    desktop.quietShell = "true";
    // A look goes nowhere near GitHub, whatever its pomo.conf says: it runs
    // no gh. It shows the issues its files hold and asks for no others, and
    // with nobody to close an issue, none is marked done in it.
    desktop.githubOffline = true;
    // A look runs nobody's scripts.
    desktop.hooks = false;
    return desktop;
}
