#pragma once

#include <QJsonObject>
#include <QLocalServer>
#include <QLockFile>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <functional>
#include <memory>

class Alarm;
class Backend;
class Quiet;

// Lets other programs see and drive the running Pomo. It publishes the timer
// to a small JSON file that the Omarchy bar widget watches, and listens on a
// local socket for `pomo toggle`, `pomo skip`, and Pomo's other commands.
//
// One Pomo at a time owns a runtime directory: it holds a lock there for as
// long as it lives, and a Pomo that finds the lock taken leaves the socket
// and the state file to their owner.
class Control : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool outdated READ outdated NOTIFY outdatedChanged)

public:
    explicit Control(Backend *backend, const QString &directory = {}, QObject *parent = nullptr);
    // On the lock that claim() took for this Pomo; with none, it isn't the owner.
    Control(Backend *backend, std::unique_ptr<QLockFile> lock, const QString &directory = {},
            QObject *parent = nullptr);
    ~Control() override;

    // Takes the lock for a Pomo about to start, before it reads the timer,
    // so that one that finds it taken leaves the timer alone: null then.
    static std::unique_ptr<QLockFile> claim(const QString &directory = {});

    // Has the alarm and quiet focus seen and switched from outside as well.
    void attach(Alarm *alarm, Quiet *quiet);

    // False when another Pomo already runs on this directory.
    bool owner() const { return m_owner; }
    bool listening() const { return m_server.isListening(); }
    // True once the program this Pomo was started from has been replaced by
    // an upgrade: the Pomo that is open is then older than the one installed.
    bool outdated() const { return m_outdated; }
    QString statePath() const { return m_directory + "/state.json"; }

    // What the running Pomo made of a command, or that there is none to ask.
    // Late: a Pomo is there but didn't answer in time, so the command may
    // still land. Failed: it knew the command and could not do it, which is
    // what becomes of a done mark that GitHub could not be told of. The
    // answer is waited for for so many milliseconds.
    enum Answer { Done, Unknown, Nobody, Late, Failed };
    static Answer ask(const QString &command, const QString &directory = {}, int patience = 2000);
    // True when a running Pomo took the command.
    static bool send(const QString &command, const QString &directory = {}) { return ask(command, directory) == Done; }
    static QString defaultDirectory();
    // The state a live Pomo last published, with the time left worked out
    // for this moment; empty when no Pomo runs.
    static QJsonObject liveState(const QString &directory = {});

    // Runs one command against the backend; false when it's unknown. A
    // command that is known is done by the time this returns, but for a done
    // mark on an issue, which is made once GitHub has been told. So whoever
    // needs to know how it went hands over `then`: it is called once for a
    // known command, when it is done or given up, with whether it was done.
    bool handle(const QString &command, const std::function<void(bool done)> &then = {});

    // The state the bar widget reads, written atomically.
    void publish();
    // The Omarchy shell, to be told when the state changed, so the widget
    // has no need to keep looking. Without one, nobody is told.
    void setShell(const QString &shell) { m_shell = shell; }

signals:
    void showRequested();
    void quitRequested();
    void outdatedChanged();

private:
    Backend *m_backend;
    QPointer<Alarm> m_alarm;
    QPointer<Quiet> m_quiet;
    QString m_directory;
    std::unique_ptr<QLockFile> m_lock;
    bool m_owner = false;
    bool m_outdated = false;
    QLocalServer m_server;
    QString m_shell;
    QTimer m_tell;
};
