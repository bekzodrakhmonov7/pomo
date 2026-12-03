#pragma once

#include <QLocalServer>
#include <QObject>
#include <QString>

class Backend;

// Lets other programs see and drive the running Pomo. It publishes the timer
// to a small JSON file that the Omarchy bar widget watches, and listens on a
// local socket for `pomo toggle`, `pomo skip`, `pomo reset`, and `pomo show`.
class Control : public QObject {
    Q_OBJECT

public:
    explicit Control(Backend *backend, const QString &directory = {}, QObject *parent = nullptr);
    ~Control() override;

    bool listening() const { return m_server.isListening(); }
    QString statePath() const { return m_directory + "/state.json"; }

    // Sends one command to a running Pomo; false when none is running.
    static bool send(const QString &command, const QString &directory = {});
    static QString defaultDirectory();

    // Runs one command against the backend; false when it's unknown.
    bool handle(const QString &command);

    // The state the bar widget reads, written atomically.
    void publish();

signals:
    void showRequested();

private:
    Backend *m_backend;
    QString m_directory;
    QLocalServer m_server;
};
