#pragma once

#include <QObject>
#include <QPointer>
#include <QString>

class Backend;

// Tells the user's own scripts what the timer does, through Omarchy's hooks:
// ~/.config/omarchy/hooks/pomo, or the files in pomo.d beside it, are run
// with what happened and the phase it happened to,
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
    // The runner is omarchy-hook, asked only when a pomo hook exists; tests
    // pass their own, which is always asked.
    explicit Hooks(Backend *backend, const QString &runner = {}, QObject *parent = nullptr);

private:
    void changed();
    void run(const QString &event, int phase);

    QPointer<Backend> m_backend;
    QString m_runner;
    bool m_always = false;
    bool m_running = false;
    int m_phase = 0;
};
