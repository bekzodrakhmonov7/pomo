#pragma once

#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <functional>
#include <vector>

#include "backend.h"

// Keeps the desktop quiet while a focus phase runs: turns on the Omarchy
// shell's Do Not Disturb when focus starts counting, and lifts it when focus
// pauses or ends, before the notification that says so goes out. It lifts
// only what it turned on, so a Do Not Disturb the user set stays theirs.
//
// The shell keeps Do Not Disturb across restarts, so Pomo notes that it is
// holding it in a file beside the saved timer. A Pomo that was killed in the
// middle of focus finds the note at its next start and lifts what it left on.
class Quiet : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled NOTIFY changed)
    Q_PROPERTY(bool holding READ holding NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)

public:
    // The shell is omarchy-shell on the desktop. With none, nobody is asked:
    // every notification goes out at once, and Do Not Disturb is held only
    // as the note beside the timer says, as in a look.
    explicit Quiet(Backend *backend, const QString &shell = {}, QObject *parent = nullptr);
    ~Quiet() override;

    bool enabled() const { return m_enabled; }
    // Whether Do Not Disturb is on because Pomo turned it on.
    bool holding() const { return m_holding; }
    QString error() const;
    QString noteFile() const { return m_noteFile; }

    Q_INVOKABLE void toggle();
    void setEnabled(bool enabled);

    // Runs `then` once the desktop has caught up with the timer: at once
    // when nothing is under way, otherwise when the shell has answered.
    void afterwards(std::function<void()> then);

    // Lifts Do Not Disturb before Pomo goes away, waiting for the shell.
    void release();

    // How long after a lift that failed each further try comes; the last
    // wait repeats. Tests shorten them.
    void setRetries(const QList<int> &waits) { m_retries = waits; }

signals:
    void changed();

private:
    enum Step { Idle, Asking, Silencing, Lifting };
    enum Trouble { None, Silence, Lift };

    bool wanted() const;
    void sync();
    void ask(Step step, const QStringList &arguments);
    void answered(bool ok, const QString &answer = {});
    void setHolding(bool holding);
    void report(Trouble trouble);

    QPointer<Backend> m_backend;
    QString m_settingsFile;
    QString m_noteFile;
    QString m_shell;
    QProcess m_process;
    QTimer m_timeout;
    // A Do Not Disturb that couldn't be lifted is tried again, by itself.
    QTimer m_retry;
    QList<int> m_retries{2000, 5000, 15000, 60000};
    int m_tries = 0;
    Step m_step = Idle;
    bool m_enabled = true;
    bool m_holding = false;
    // Which way the last change of the timer was acted on, so each change is
    // tried once and a shell that doesn't answer isn't asked again and again.
    bool m_applied = false;
    bool m_releasing = false;
    // Kept as what went wrong rather than as a sentence, so the sentence
    // follows a language switch.
    Trouble m_trouble = None;
    std::vector<std::function<void()>> m_waiting;
};
