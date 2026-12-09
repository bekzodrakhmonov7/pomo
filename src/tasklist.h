#pragma once

#include <QSet>
#include <QString>
#include <QVector>
#include <functional>

// The task list, and the file it is kept in, in Pomo's state directory
// beside the saved timer and the history.
//
// The task list is the open tasks, the ones the focus sessions are spent
// on: what open() gives, and what named() and findOrAdd() look among. This
// class keeps more than the list. A task that is no longer open, because it
// is done, removed, gone or set aside, has left the task list and stays
// here and in the file, so the stats can still name it and the change that
// took it off the list can be taken back. task() finds any of them.
//
// Nothing else reads or writes that file: the timer asks here for its
// current task, the stats for what a task is called now, and `pomo tasks`
// for what to print.
class TaskList {
public:
    // Where a task comes from. A local task is one made in Pomo itself. One
    // from GitHub is an issue there, open and assigned to the user: it is in
    // the list because GitHub said so, and is changed on GitHub.
    enum Source { Local, GitHub };
    // A task is open until its user marks it done, or takes it off the task
    // list without having done it: removed. An issue is open for as long as
    // GitHub gives it. One that GitHub no longer gives, closed there or
    // assigned to someone else, is gone: nobody marked it done here, and it
    // is open again, the task it was, when GitHub gives it again.
    //
    // Set aside is what an issue is while the GitHub source is switched off:
    // off the task list like a gone one, but only for as long. The file
    // knows nothing of it, and keeps such an issue as the last answer left
    // it: open.
    enum State { Open, Done, Removed, Gone, Aside };

    struct Task {
        // Made up once and never changed, so a task stays itself whatever
        // becomes of its name. No task has an empty one.
        QString id;
        QString name;
        // Of a local task: the name it was added under, which a rename leaves
        // as it is. A history from before the task list knows the task by
        // it. An issue has none.
        QString addedAs;
        Source source = Local;
        State state = Open;
        // When it was added, as clock time.
        qint64 addedAt = 0;
        // When it was marked done, as clock time; 0 for a task that is open.
        qint64 doneAt = 0;
        // Of an issue: when its done mark was last taken back here, which
        // opened it again on GitHub, as clock time; 0 when none ever was.
        qint64 openedAgainAt = 0;
        // Of an issue: the repository it is in, as owner/name, its number
        // there, and its address. A local task has none of them.
        QString repository;
        int number = 0;
        QString url;

        // What marks the task as one from elsewhere, for whoever shows it:
        // an issue's repository and number, as GitHub writes them,
        // owner/name#12. A local task has no mark.
        QString mark() const;

        // What others ask of a task, so that nobody but the task list has
        // to read its state and source. Whether it is on the task list, an
        // open task; whether it was marked done; and whether it is an
        // issue, which comes from GitHub and is changed there.
        bool isOpen() const { return state == Open; }
        bool isDone() const { return state == Done; }
        bool isIssue() const { return source == GitHub; }
        // Whether it is an issue that GitHub has open, as far as the last
        // answer says: one on the task list, or one set aside while its
        // source is switched off.
        bool isOpenOnGitHub() const { return isIssue() && (state == Open || state == Aside); }
    };

    // An issue as GitHub gives it: where it is, and what it is called there.
    struct Issue {
        QString repository;
        int number = 0;
        QString title, url;
    };

    using Clock = std::function<qint64()>;

    // The task list kept in that directory, as it was last saved. The clock
    // says when a task is added; tests pass their own.
    explicit TaskList(const QString &directory, Clock clock = {});

    // A name as Pomo keeps it: one line, and not a long one.
    static QString tidy(const QString &name);

    // The open task of that name, added as a local task when there is none.
    // A name with nothing in it is no task: what comes back has no id.
    Task findOrAdd(const QString &name);
    // The open task of that name, tidied first: the one that adding the name
    // would give back instead of a new one. A name no open task has gives
    // back a task with no id.
    Task named(const QString &name) const;
    // The task of that id, open or not. An id no task has gives back one
    // with no id.
    Task task(const QString &id) const;
    // The local task that was added under that name, whatever has become of
    // it since: renamed, done or removed. The earliest added, where the
    // name was given to one task after another. A name no local task was
    // added under gives back a task with no id.
    Task addedUnder(const QString &name) const;
    // The open tasks, in the order they were added.
    QVector<Task> open() const;

    // The id of the task an issue is: made of its repository and its number,
    // so the issue is the same task whenever GitHub names it again, and
    // whatever becomes of its title. No local task's id looks like one.
    static QString issueId(const QString &repository, int number);
    // The repository in an issue's id, as owner/name: what still says where
    // an issue is once the task list no longer knows the task. An id that
    // is not an issue's, as no local task's is, has none.
    static QString repositoryIn(const QString &id);
    // Takes in what GitHub answered: the open issues assigned to the user,
    // all of them. The answer replaces the issues the task list had. Each
    // one it has no task for becomes a task, whose source is GitHub and
    // whose name is the issue's title, tidied; they are added in the order
    // of the answer. An open issue that is not in the answer is gone, and
    // one that was gone and is in the answer is open again. A task stays the
    // one it was through all of it, id and all, so what it took stays with
    // it. An entry that names no issue is left out. True when the task list
    // is another for it. With the GitHub source switched off no answer is
    // taken.
    //
    // An issue that was marked done here was closed on GitHub by that, and
    // an answer that leaves it out says nothing new: it stays done. One
    // that still has it says that the issue is open on GitHub, opened again
    // there, and it is an open task again, the one it was, the mark gone.
    // But GitHub's search runs behind what GitHub was told, so for a while
    // after the mark, SearchLag, an answer that has the issue is taken for
    // the search and changes nothing. The same goes the other way round for
    // an issue whose mark was just taken back here: for so long it is not
    // gone for being left out.
    //
    // `unsure` names the issues, by id, that the answer may be behind on
    // however long ago they were marked: those GitHub was told to close or
    // to open again while it was being asked. They are left as they are, in
    // the answer or not.
    bool takeIssues(const QVector<Issue> &answer, const QSet<QString> &unsure = {});
    // How long GitHub's search is taken to run behind an issue that was
    // closed or opened again from here, in milliseconds.
    static constexpr qint64 SearchLag = 5 * 60000;

    // Says whether the GitHub source is switched on. It is taken to be until
    // someone says otherwise: the task list is then as the file has it.
    // Switched off, the list holds local tasks only. The issues GitHub last
    // gave are set aside, and are no tasks to show, to find by name, to pick
    // or to mark for as long. They are not gone: the file keeps them as the
    // last answer left them, and switched on again they are open, the tasks
    // they were, before GitHub is asked anything. True when the task list is
    // another for it.
    bool switchGitHub(bool on);

    // Something done to a task that can be taken back, and made again after
    // that: what was done, and to which task. One that says Nothing came of
    // asking for what could not be done.
    struct Change {
        enum Kind { Nothing, MarkedDone, Renamed, Removed };
        Kind kind = Nothing;
        QString id;
        // Of a rename: the name the task had, and the one it was given.
        QString from, to;
    };

    // Marks the open task of that id done, and notes when. It leaves the
    // open tasks and stays in the file. Nothing changes when no open task
    // has the id.
    Change markDone(const QString &id);

    // Whether the task of that id is Pomo's own to change: an open task
    // from a source that keeps its tasks here, as the local one does. A task
    // that comes from elsewhere is changed there. Renaming and removing both
    // ask this first, and nothing else decides it.
    bool changeable(const QString &id) const;

    // Gives the task of that id another name, tidied first. It stays the
    // task it was, id and all, so what it took stays with it. Nothing
    // changes when the task is not Pomo's own to change, or the name has
    // nothing in it, or is the one the task has, or is the name of another
    // open task: the task list is to have no two of one name.
    Change rename(const QString &id, const QString &name);

    // Takes the task of that id off the task list without marking it done.
    // It leaves the open tasks and stays in the file, as a done one does, so
    // the stats still have its name for what it took. Nothing changes when
    // the task is not Pomo's own to change.
    Change remove(const QString &id);

    // Takes a change back: a task marked done or removed is open again, as
    // if it never had been, and a renamed one has the name it had. And makes
    // a change again that was taken back. Neither is done where something
    // is in its way.
    void takeBack(const Change &change);
    void makeAgain(const Change &change);
    // What is in the way of taking a change back, or of making it again: an
    // open local task that has, by now, the name the change's own task would
    // then be open under. The task list is to have no two open local tasks
    // of one name, so such a change stays as it is. A task with no id when
    // nothing is in the way, as nothing ever is for an issue: its row has
    // its repository and number to tell it from a task of the same name.
    Task inTheWayOfTakingBack(const Change &change) const;
    Task inTheWayOfMakingAgain(const Change &change) const;

private:
    void save() const;
    // Where among the tasks the one of that id is, or -1 when none has it.
    int indexOf(const QString &id) const;
    // The open local task of that name that is not the task of that id,
    // where that one is a local task as well.
    Task twinOf(const QString &id, const QString &name) const;

    QString m_file;
    Clock m_clock;
    // Whether the GitHub source is switched on.
    bool m_gitHub = true;
    // Every task there has been, in the order added: the task list, which
    // is the open ones among them, and those that have left it.
    QVector<Task> m_tasks;
};
