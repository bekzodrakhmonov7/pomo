#pragma once

#include <QByteArray>
#include <QObject>
#include <QPointer>
#include <QSet>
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
// it again: switched on, the source is whom the timer asks for both, and it
// alone knows what GitHub is being told at any moment.
//
// Nothing waits for gh. It is started and left to answer, and the window and
// the timer go on meanwhile. When no answer comes of it the task list keeps
// the issues of the last one, and failure() says what was wrong until a
// refresh works.
class GitHub : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString failure READ failure NOTIFY failureChanged)

public:
    // gh is looked for on the PATH each time it is needed; tests pass their
    // own.
    explicit GitHub(Backend *backend, const QString &gh = {}, QObject *parent = nullptr);
    ~GitHub() override;

    // Whether pomo.conf switches the source on, as it said when Pomo started.
    // Off, the task list holds no issues, and is told so here.
    bool enabled() const { return m_enabled; }
    // Whether a pomo.conf switches the source on, for whoever has no source
    // to ask: `pomo tasks`, with Pomo closed.
    static bool switchedOn(const QString &settingsFile);

    // Brings the issues in the task list up to date: one search for the open
    // issues assigned to whoever is signed in to gh, whose answer goes to
    // the task list when it comes. One that is under way is not started a
    // second time. With the source off, nothing is run.
    //
    // An answer says nothing of an issue that GitHub was told to close or
    // to open again while the answer was on its way: it may be from before
    // the change, and the task is left to the one who made it.
    Q_INVOKABLE void refresh();
    // Whether a refresh is under way: GitHub was asked, and has not answered
    // yet.
    bool refreshing() const { return m_refreshing; }

    // What was wrong when the issues were last to be refreshed, for the
    // window to say in its notes: "no gh" when gh is not installed, "not
    // signed in" when nobody is signed in to it, "no answer" for anything
    // else, which as far as gh tells is no network. Empty once a refresh has
    // worked, and before any was tried. It is a word and not a sentence, so
    // that the sentence follows the language. The task list has the issues
    // of the last answer meanwhile.
    QString failure() const;

    // From here on no gh is run: GitHub is asked for nothing and told
    // nothing. The task list keeps the issues it has, there is no failure
    // to tell of, and the timer has nobody to close an issue, so it leaves
    // them as they are. A look at the window does this, which is to show
    // what its files hold and go nowhere.
    void stayOffline();

    // How long gh is given to answer before it is given up on. Tests shorten
    // it.
    void setPatience(int ms) { m_patience = ms; }

signals:
    void failureChanged();
    // What GitHub is being told, or could not be told, in words for the
    // user. They go where the timer's go: the timer's announced() passes
    // them on to the bottom line.
    void announced(const QString &what);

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

    // Something GitHub is being told and has not answered yet: to close an
    // issue or to open it again, and who is to hear how it went.
    struct Telling {
        TaskList::Task issue;
        Backend::Telling what = Backend::Telling::Close;
        QVector<std::function<void(bool worked)>> then;
    };
    // Tells GitHub to close an issue, or to open it again, and says so in
    // the bottom line. Nothing waits for the answer: `told` is what becomes
    // of the task once GitHub has done it, and the task stays as it is
    // until then, and for good when GitHub could not be told, which the
    // bottom line says too. `then` hears how it went.
    //
    // One call is under way for an issue at a time: asked for again while
    // GitHub is still being told, nothing more is started, and whoever
    // asked hears how the call that is under way went.
    //
    // The issue is named to gh by its address, which says where it is
    // whatever folder Pomo was started in. An issue that has none is named
    // to no gh, and that has not worked.
    void tell(const TaskList::Task &issue, Backend::Telling what, std::function<void()> told,
              std::function<void(bool worked)> then);
    // The one place telling GitHub of the issue of that id ends, whatever
    // came of it.
    void ended(const QString &id, bool worked, const std::function<void()> &told);
    // Where among what GitHub is being told the issue of that id is, or -1.
    int tellingOf(const QString &id) const;

    QPointer<Backend> m_backend;
    QString m_gh;
    bool m_enabled = false;
    bool m_offline = false;
    bool m_refreshing = false;
    // What GitHub is being told at this moment, an entry for each issue.
    QVector<Telling> m_telling;
    // The issues, by id, that GitHub was being told of when the search
    // under way was started, or has been told of since. That search may
    // answer as things were before or after, so of these issues its answer
    // is taken to say nothing.
    QSet<QString> m_toldMeanwhile;
    // How the last refresh ended.
    Answer::Kind m_ended = Answer::Fine;
    // A search took a second or so over a good network when this was written.
    int m_patience = 30000;
};
