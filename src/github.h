#pragma once

#include <QByteArray>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <functional>

#include "backend.h"

// The GitHub source of the task list: the open issues assigned to the user,
// in any repository, as tasks beside the local ones.
//
// It is off until pomo.conf switches it on, and off it runs nothing: a timer
// goes on the network only for someone who asked it to. Switched on, it
// reaches GitHub by running gh, the GitHub command line, where the user is
// signed in already. Pomo keeps no token of its own.
//
// A task that is an issue is done when the issue is closed. So marking it
// done has gh close the issue on GitHub, and taking the mark back has gh open
// it again: switched on, the source is whom the timer asks for both.
//
// Nothing waits for gh. It is started and left to answer, and the window and
// the timer go on meanwhile.
class GitHub : public QObject {
    Q_OBJECT

public:
    // gh is looked for on the PATH each time it is needed; tests pass their
    // own.
    explicit GitHub(Backend *backend, const QString &gh = {}, QObject *parent = nullptr);
    ~GitHub() override;

    // Whether pomo.conf switches the source on, as it said when Pomo started.
    bool enabled() const { return m_enabled; }

    // Brings the issues in the task list up to date: one search for the open
    // issues assigned to whoever is signed in to gh, whose answer goes to
    // the task list when it comes. One that is under way is not started a
    // second time. With the source off, nothing is run.
    Q_INVOKABLE void refresh();

    // How long gh is given to answer before it is given up on. Tests shorten
    // it.
    void setPatience(int ms) { m_patience = ms; }

private:
    // What came of running gh: it did what it was asked and printed this, or
    // it is not there to run, or nobody is signed in to it, or it failed some
    // other way, which as far as gh tells is no network.
    struct Answer {
        enum Kind { Fine, NoGh, NotSignedIn, Failed };
        Kind kind = Failed;
        QByteArray printed;
    };

    // Runs gh with these arguments and hands over what came of it, once,
    // when it has: every call to gh goes through here. Each is a process of
    // its own, so one does not wait for another.
    void run(const QStringList &arguments, std::function<void(const Answer &)> then);
    // The one place a refresh ends, whatever came of it.
    void refreshed(Answer answer);
    // Closes an issue on GitHub, or opens it again, and says whether that
    // worked once gh has answered. The issue is named to gh by its address,
    // which says where it is whatever folder Pomo was started in. An issue
    // that has none is named to no gh, and that has not worked.
    void tell(const TaskList::Task &issue, bool close, std::function<void(bool worked)> then);

    QPointer<Backend> m_backend;
    QString m_gh;
    bool m_enabled = false;
    bool m_refreshing = false;
    // A search took a second or so over a good network when this was written.
    int m_patience = 30000;
};
