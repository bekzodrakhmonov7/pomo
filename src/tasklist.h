#pragma once

#include <QString>
#include <QVector>
#include <functional>

// The task list: the tasks the focus sessions are spent on, and the file
// they are kept in, in Pomo's state directory beside the saved timer and the
// history. Nothing else reads or writes that file: the timer asks here for
// its current task, the stats for what a task is called now, and
// `pomo tasks` for what to print.
//
// A task that is no longer open stays in the file, so the stats can still
// name it.
class TaskList {
public:
    // Where a task comes from. A local task is one made in Pomo itself.
    enum Source { Local };
    enum State { Open, Done };

    struct Task {
        // Made up once and never changed, so a task stays itself whatever
        // becomes of its name. No task has an empty one.
        QString id;
        QString name;
        Source source = Local;
        State state = Open;
        // When it was added, as clock time.
        qint64 addedAt = 0;
        // When it was marked done, as clock time; 0 for a task that is open.
        qint64 doneAt = 0;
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
    // The task of that id, open or not. An id no task has gives back one
    // with no id.
    Task task(const QString &id) const;
    // The open tasks, in the order they were added.
    QVector<Task> open() const;

    // Marks the open task of that id done, and notes when. It leaves the
    // open tasks and stays in the file. False, and nothing changes, when no
    // open task has the id.
    bool markDone(const QString &id);

private:
    void save() const;

    QString m_file;
    Clock m_clock;
    // Every task there has been, in the order added.
    QVector<Task> m_tasks;
};
