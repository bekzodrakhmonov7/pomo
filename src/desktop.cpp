#include "desktop.h"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

Desktop Desktop::ofThisComputer() {
    Desktop desktop;
    // Left alone, the alarm rings nothing and shows nothing, so they are
    // named by their bare names, looked up on the PATH as they start: the
    // player that is there as Pomo starts, pw-play or else paplay, and
    // omarchy-osd. With neither player it is pw-play, which the alarm then
    // says is missing.
    const bool paplayAlone = QStandardPaths::findExecutable("pw-play").isEmpty()
                             && !QStandardPaths::findExecutable("paplay").isEmpty();
    desktop.alarmPlayer = paplayAlone ? "paplay" : "pw-play";
    desktop.alarmDisplay = "omarchy-osd";
    // Left alone, quiet focus silences nothing and no bar is refreshed, so
    // omarchy-shell is named by its bare name, looked up on the PATH as it
    // starts. Where it is missing, quiet focus says it couldn't silence
    // notifications.
    desktop.shell = "omarchy-shell";
    // Left alone, no hook hears the timer, so they are named: omarchy-hook
    // by its bare name, looked up on the PATH as it starts, and the folder
    // it runs the hooks from, Omarchy's under the home folder, whatever
    // XDG_CONFIG_HOME says.
    desktop.hookRunner = "omarchy-hook";
    desktop.hooksDirectory = QDir::homePath() + "/.config/omarchy/hooks";
    // Left alone, the timer sends no notification, so the sender is named by
    // its bare name, looked up on the PATH as it starts: Omarchy's where it
    // is there as Pomo starts, or else notify-send. With neither it is
    // notify-send, which the window then says is missing.
    desktop.notificationSender = QStandardPaths::findExecutable("omarchy-notification-send").isEmpty()
                                     ? "notify-send"
                                     : "omarchy-notification-send";
    // Left alone, no Hyprland is asked, so in a Hyprland session they are
    // named: hyprctl by its bare name, looked up on the PATH as it starts,
    // and the event socket of the session's instance, where Hyprland keeps
    // it, in the session's runtime folder. That folder is XDG_RUNTIME_DIR,
    // not runtimeDirectory, which is Pomo's own.
    const QString instance = qEnvironmentVariable("HYPRLAND_INSTANCE_SIGNATURE");
    if (!instance.isEmpty()) {
        desktop.hyprctl = "hyprctl";
        desktop.hyprlandEvents = qEnvironmentVariable("XDG_RUNTIME_DIR") + "/hypr/" + instance + "/.socket2.sock";
    }
    return desktop;
}

Desktop Desktop::forALook(const QString &files) {
    Desktop desktop;
    desktop.runtimeDirectory = files + "/run";
    // A look goes nowhere near GitHub, whatever its pomo.conf says: it runs
    // no gh. It shows the issues its files hold and asks for no others, and
    // with nobody to close an issue, none is marked done in it.
    desktop.githubOffline = true;
    // A look keeps the rounding of the Hyprland it is drawn on: it asks the
    // hyprctl the app would, and hears the same event socket.
    const Desktop computer = ofThisComputer();
    desktop.hyprctl = computer.hyprctl;
    desktop.hyprlandEvents = computer.hyprlandEvents;
    return desktop;
}

Backend::Notifier Desktop::notifier() const {
    if (notificationSender.isEmpty())
        return {};
    // The button runs pomo start. Its text is the timer's, translated as each
    // notification is sent, in the language of that moment.
    return [sender = notificationSender](const QString &title, const QString &body) {
        if (QFileInfo(sender).fileName() == "omarchy-notification-send")
            return QProcess::startDetached(sender, {"--app-name", "Pomo", "-i", "pomo", "-u", "normal", "--sticky",
                                                    title, body, "--action", Backend::tr("Start"), "pomo", "start"});
        return QProcess::startDetached(sender, {"--app-name=Pomo", "--icon=pomo", title, body});
    };
}

Backend::Dismisser Desktop::dismisser() const {
    if (shell.isEmpty())
        return {};
    return [program = shell](const QString &title) {
        QProcess::startDetached(program, {"-q", "notifications", "dismiss", title});
    };
}
