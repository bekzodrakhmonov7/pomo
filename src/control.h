#pragma once

#include <QLocalServer>
#include <QObject>
#include <QPointer>
#include <QString>

class Alarm;
class Backend;
class Quiet;

// Lets other programs see and drive the running Pomo. It publishes the timer
// to a small JSON file that the Omarchy bar widget watches, and listens on a
// local socket for `pomo toggle`, `pomo skip`, and Pomo's other commands.
class Control : public QObject {
    Q_OBJECT

public:
    explicit Control(Backend *backend, const QString &directory = {}, QObject *parent = nullptr);
    ~Control() override;

    // Has the alarm and quiet focus seen and switched from outside as well.
    void attach(Alarm *alarm, Quiet *quiet);

    bool listening() const { return m_server.isListening(); }
    QString statePath() const { return m_directory + "/state.json"; }

    // What the running Pomo made of a command, or that there is none to ask.
    enum Answer { Done, Unknown, Nobody };
    static Answer ask(const QString &command, const QString &directory = {});
    // True when a running Pomo took the command.
    static bool send(const QString &command, const QString &directory = {}) { return ask(command, directory) == Done; }
    static QString defaultDirectory();

    // Runs one command against the backend; false when it's unknown.
    bool handle(const QString &command);

    // The state the bar widget reads, written atomically.
    void publish();

signals:
    void showRequested();

private:
    Backend *m_backend;
    QPointer<Alarm> m_alarm;
    QPointer<Quiet> m_quiet;
    QString m_directory;
    QLocalServer m_server;
};
