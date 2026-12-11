#pragma once

#include <QObject>
#include <QPointer>
#include <QString>

class Backend;

// Tells the user's own scripts what the timer does, through Omarchy's hooks:
// the hook named pomo in the hooks' folder, ~/.config/omarchy/hooks on the
// desktop, or the files in pomo.d beside it, are run with what happened and
// the phase it happened to,
//
//   start focus    pause focus    end focus
//   start short_break ...         end long_break
//
// so a script can pause the music for focus or dim the lights for a break.
// When the sessions have a task (`pomo task`), it follows as one more word.
// `end` is a phase running out by itself, not one that was skipped.
class Hooks : public QObject {
    Q_OBJECT

public:
    // The runner, omarchy-hook on the desktop, runs the hooks of the folder
    // handed over. It is started with pomo and the words above, and only
    // while that folder has a pomo hook or a pomo.d folder in it, looked for
    // at each event, so a hook made while Pomo is open hears the next one.
    // With no runner or no folder, nothing is ever started.
    explicit Hooks(Backend *backend, const QString &runner = {}, const QString &directory = {},
                   QObject *parent = nullptr);

private:
    void changed();
    void run(const QString &event, int phase);

    QPointer<Backend> m_backend;
    QString m_runner;
    QString m_directory;
    bool m_running = false;
    int m_phase = 0;
};
