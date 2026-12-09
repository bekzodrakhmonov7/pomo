#pragma once

#include <QDate>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVector>
#include <functional>

#include "tasklist.h"

class QJsonObject;

// The timer itself: which phase it is in, how long is left, and what comes
// next. Time comes from an injected clock and notifications go through an
// injected notifier, so tests can run a whole cycle without waiting.
//
// The timer is saved to disk on every change and picked up again at start,
// so closing or crashing Pomo loses nothing: a running phase keeps counting
// toward the same end time, and finished sessions stay counted.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(int phase READ phase NOTIFY stateChanged)
    Q_PROPERTY(QString phaseName READ phaseName NOTIFY stateChanged)
    Q_PROPERTY(bool running READ running NOTIFY stateChanged)
    Q_PROPERTY(int remaining READ remaining NOTIFY remainingChanged)
    Q_PROPERTY(int total READ total NOTIFY stateChanged)
    Q_PROPERTY(double progress READ progress NOTIFY remainingChanged)
    Q_PROPERTY(int completed READ completed NOTIFY stateChanged)
    Q_PROPERTY(int cyclePosition READ cyclePosition NOTIFY stateChanged)
    Q_PROPERTY(int cycleLength READ cycleLength CONSTANT)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY stateChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(bool waiting READ waiting NOTIFY stateChanged)
    Q_PROPERTY(QString task READ task WRITE setTask NOTIFY stateChanged)
    Q_PROPERTY(QString taskId READ taskId NOTIFY stateChanged)

public:
    enum Phase { Focus, ShortBreak, LongBreak };
    Q_ENUM(Phase)

    using Clock = std::function<qint64()>;
    using Notifier = std::function<bool(const QString &title, const QString &body)>;
    // Holds a notification back until the desktop will show it: the gate is
    // handed the sending, and runs it when the time has come.
    using Gate = std::function<void(std::function<void()> send)>;

    // `awake` is a clock that stands still while the computer sleeps; the
    // difference between the two is how a sleep, or a change of the system
    // time, is told from time passing. Tests that give one clock get no such
    // difference.
    explicit Backend(const QString &settingsFile = {}, Clock clock = {}, Notifier notifier = {},
                     Clock awake = {}, QObject *parent = nullptr);

    int phase() const { return m_phase; }
    QString phaseName() const;
    bool running() const { return m_running; }
    int remaining() const;
    int total() const { return m_totalMs / 1000; }
    double progress() const;
    int completed() const { return m_completed; }
    int cyclePosition() const { return m_completed % m_cycleLength + 1; }
    int cycleLength() const { return m_cycleLength; }
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    QString error() const;

    // A phase ran out and the next one hasn't been touched yet: Pomo is
    // waiting for its user. Since when, as clock time, or 0.
    bool waiting() const { return m_waitingSince > 0; }
    qint64 waitingSince() const { return m_waitingSince; }

    // The current task's name, or empty when there is none. The current
    // task is a task of the task list, held by its id; it is kept until it
    // is changed, and every focus session finished under it is written down
    // with it. Setting it picks the open task of that name from the list,
    // adding one when there is none; an empty name clears it. Neither counts
    // as touching the timer.
    QString task() const { return m_tasks.task(m_taskId).name; }
    void setTask(const QString &name);
    // The current task's id, or empty when there is none. Picking makes the
    // open task of an id the current task; an id that no open task has picks
    // nothing. Like naming one, it does not count as touching the timer.
    QString taskId() const { return m_taskId; }
    Q_INVOKABLE void pickTask(const QString &id);

    // Marks the open task of an id done: it leaves the task list and keeps
    // what it took in the stats. Nothing else marks a task done, least of
    // all the end of a focus session. An id that no open task has marks
    // nothing. What was marked is said with announced(), and undo() takes
    // the mark back.
    //
    // The current task, marked done while a focus phase is running or paused
    // partway, stays the current task until that phase is over: it runs out,
    // or is skipped or restarted. A session that finishes is so still added
    // to it. Marked at any other time, it is the current task no longer.
    //
    // An issue is done once it is closed on GitHub, which is asked for here
    // and answered later: announced() says that GitHub is being told, the
    // task is as it was until GitHub has answered, and it stays so when
    // GitHub could not be told, which announced() says as well. Nothing
    // waits for the answer. With nobody to tell GitHub, as while that source
    // is switched off, an issue stays as it is, and announced() says that
    // issues are changed on GitHub.
    Q_INVOKABLE void markDone(const QString &id);
    // The same, for whoever needs to hear how it went, as `pomo task --done`
    // does: `then` is called once, when the mark is made or given up, with
    // false where an issue stays open because GitHub was not told. A task
    // with nothing left to mark is no failure.
    void markDone(const QString &id, std::function<void(bool done)> then);

    // Tells GitHub of a done mark on an issue: closes the issue there, or
    // opens it again, and says afterwards whether that worked, at once or
    // later. The GitHub source sets it when it is switched on. Setting
    // another gives up on what the one before was still to answer.
    using Closer = std::function<void(const TaskList::Task &issue, bool close, std::function<void(bool worked)> then)>;
    void setCloser(Closer closer);

    // Adds a local task of that name to the task list, and gives back its
    // id, for whoever asked to point at it. The task list has no two open
    // tasks of one name: where one has the name already, none is added and
    // that one's id comes back. A name with nothing in it adds nothing and
    // gives no id. Adding is not picking: the current task stays the one it
    // was. What came of it is said with announced().
    Q_INVOKABLE QString addTask(const QString &name);

    // The name of the task of an id, for whoever is about to rename it to
    // start from. A task that is not Pomo's own to change has none to give:
    // nothing is typed over a name that would not be taken. Asked for an
    // issue's, announced() says that issues are changed on GitHub.
    Q_INVOKABLE QString nameToRename(const QString &id);
    // Gives the open task of an id another name. It stays the task it was:
    // its sessions stay with it, and the stats show them under the new
    // name; it stays the current task if it was. A name another open task
    // has is not given a second time. The id that comes back is that of the
    // open task that has the name now, the renamed one or the one that had
    // it already, for whoever asked to point at it; none when nothing came
    // of it. What came of it is said with announced(), and undo() gives a
    // renamed task the name it had.
    Q_INVOKABLE QString renameTask(const QString &id, const QString &name);

    // Takes the open task of an id off the task list without marking it
    // done: something that will not be done after all. What it took stays
    // in the stats under its name. As the current task it is treated as a
    // done one is: kept until a focus phase under way is over, and the
    // current task no longer at once when there is none. A task that is not
    // Pomo's own to change stays: of an issue, announced() says that issues
    // are changed on GitHub. What was removed is said with announced(), and
    // undo() brings it back.
    Q_INVOKABLE void removeTask(const QString &id);

    // Takes in what GitHub answered when asked for the open issues assigned
    // to the user: the one way an answer reaches the task list, whoever did
    // the asking. The answer replaces the issues the list had: an issue it
    // has no task for becomes one, one that is no longer in the answer
    // leaves the list and keeps what it took in the stats, and one whose
    // title changed has the new title. An issue that leaves as the current
    // task is treated as a task marked done is: kept until a focus phase
    // under way is over, and the current task no longer at once when there
    // is none. The timer is not touched by any of it, and nothing is said.
    //
    // An issue that was marked done here is open again when an answer still
    // has it some minutes after the mark: it was opened again on GitHub.
    // That mark is then no longer undo()'s to take back, nor is a mark
    // redo()'s to make again once its issue has left the task list. Sooner
    // after a mark was made or taken back here, the answer is taken to be
    // behind, and says nothing of that issue. Neither does it of the issues
    // named in `unsure`, by id: those GitHub was told to close or to open
    // again while it was being asked.
    void takeIssues(const QVector<TaskList::Issue> &answer, const QSet<QString> &unsure = {});
    // Says whether the GitHub source is switched on, which the source does
    // once it has read pomo.conf; until then the task list is as its file
    // has it. Switched off, the list holds local tasks only: the issues of
    // the last answer are set aside, to be back the moment the source is on
    // again, and one that is the current task is treated as one that left
    // the list is.
    void switchGitHub(bool on);

    // The task list, for whoever shows it. It changes only through the
    // timer, which says so with tasksChanged().
    const TaskList &tasks() const { return m_tasks; }

    // Clock time the phase ends while running, or 0 while paused.
    qint64 endsAt() const { return m_running ? m_endMs : 0; }

    int lengthMinutes(Phase phase) const { return m_lengths[phase] / 60000; }
    QString settingsFile() const { return m_settingsFile; }
    // Where pomo.conf is when a Pomo is not told of another.
    static QString defaultSettingsFile();
    QString stateFile() const { return m_stateFile; }
    // One line for every focus session that ran to its end.
    QString historyFile() const;

    // Sessions and minutes of focus for each task in the history, the most
    // minutes first. They are counted by the task's id and come under the
    // name the task has now in the task list. Sessions written before there
    // was a list have a name and no id: they are counted for the local task
    // that was added under that name, the earliest where there were several,
    // and under the name alone where there was none. The sessions of no
    // task come with neither. `latest` says where a task's latest session
    // is in the history: the number of its line. The history is written in
    // the order the sessions finish, so the larger number is the later
    // session, whatever the clock said at the time.
    //
    // They are added up from what a Pomo saved in its state directory, the
    // history and the task list, so no Pomo needs to be open. This is what
    // `pomo stats --by-task` prints.
    struct TaskTotal { QString id, task; int sessions = 0, minutes = 0, latest = 0; };
    static QVector<TaskTotal> taskTotals(const QString &stateDirectory);

    // A row of the task list: an open task, the finished focus sessions the
    // history has for it with the minutes they add up to, and whether it is
    // the current task.
    struct TaskRow { TaskList::Task task; int sessions = 0, minutes = 0; bool current = false; };
    // The task list as it is shown, a row for each open task: the current
    // task; then the tasks that were worked on, the one with the latest
    // finished session first; then the ones not started, in the order they
    // were added. The order is worked out from the history each time it is
    // asked for, and kept nowhere.
    QVector<TaskRow> taskRows() const;
    // The same of a Pomo that need not be open, from what it saved in its
    // state directory: the task list, the history, and the current task as
    // the saved timer has it; and with the issues among them only when the
    // GitHub source is switched on. This is what `pomo tasks` prints.
    static QVector<TaskRow> taskRows(const QString &stateDirectory, bool gitHub);

    // Sessions finished today, in the last seven days, and ever.
    struct Stats { int today = 0, week = 0, all = 0; int todayMinutes = 0, weekMinutes = 0, allMinutes = 0; };
    static Stats stats(const QString &historyFile, qint64 now);
    // The day a moment belongs to. A day turns over at four in the morning,
    // so a session that runs past midnight still belongs to the evening.
    static QDate dayOf(qint64 ms);
    void setNotificationGate(Gate gate) { m_gate = std::move(gate); }
    // Takes a notification down again once it has been answered.
    using Dismisser = std::function<void(const QString &title)>;
    void setDismisser(Dismisser dismisser) { m_dismisser = std::move(dismisser); }
    ~Backend() override;

    Q_INVOKABLE void toggle();
    Q_INVOKABLE void skip();
    Q_INVOKABLE void reset();
    Q_INVOKABLE void adjust(int minutes);
    // Takes back the most recent thing that can still be taken back, and
    // puts back what was taken back last. The timer's skips, restarts and
    // changes of length and the task list's done marks, removals and renames
    // are in one order, the order they happened in. A phase that ends by
    // itself, and a new day, make the timer's forgotten and leave the task
    // list's.
    //
    // A task whose mark or removal is taken back is open again, and the
    // current task again if that cost it the place and no other has been
    // picked since. One whose rename is taken back has the name it had.
    // Where that would leave two open local tasks of one name, because the
    // name was given to another task meanwhile, nothing is taken back or
    // made again: announced() names the task that has the name, and the
    // step is forgotten, so that the one before it is next.
    //
    // The done mark of an issue is GitHub's to take back first, and to make
    // again: the issue is opened again there, or closed once more, and the
    // task follows when GitHub has answered, as in markDone(). Where GitHub
    // could not be told, the task and the step stay as they were. Until
    // GitHub has answered, that mark is the one step that waits: asked for
    // again, GitHub is not told a second time, and announced() says what is
    // under way. The timer's steps and a local task's never wait for GitHub.
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    // Starts the count of sessions over, with a fresh focus phase.
    Q_INVOKABLE void newCycle();

    // Checks the clock; the window's timer calls it a few times a second.
    void tick();

signals:
    void stateChanged();
    void remainingChanged();
    void errorChanged();
    // The task list is no longer what it was, or another of its tasks is the
    // current one, or none is, or a focus session was just written down.
    void tasksChanged();
    // What was just done to a task, in words for the user: added, renamed,
    // removed, marked done, or any of the last three taken back. The window
    // says it in its bottom line.
    void announced(const QString &what);
    // A phase just ran out: the moment to ring. Not sent for one that ended
    // while Pomo was closed or the computer was asleep.
    void timeUp(int phase);

private:
    // The timer as it was before a skip, a restart or a change of length. A
    // running one keeps its end time rather than the time it had left, so
    // undoing puts back the timer that would have been, not an old one.
    struct Snapshot {
        Phase phase;
        qint64 endMs, remainingMs, totalMs;
        int completed;
        bool running;
        int lengths[3];
        // How long the timer had stood still by then, and whether the change
        // that followed stopped it (a reset or a skip, not a new length).
        qint64 idleMs;
        bool stops;
        // The current task then, when it was one no longer open that the
        // focus phase under way had kept. A phase that is brought back is
        // for that task again, unless another has been picked since.
        QString keptTask;
    };

    // One thing undo() takes back: the timer as it was before a skip, a
    // restart or a change of length, or a change to the task list. Both are
    // kept together, in the order they happened in.
    struct Step {
        bool ofTheTimer = true;
        Snapshot timer{};
        TaskList::Change change;
        // Whether the change took the current task off the task list. Taken
        // back, the task is then the current one again.
        bool wasCurrent = false;
    };

    Snapshot snapshot() const;
    void restore(const Snapshot &s);
    void remember(bool stops = true);
    void remember(const Step &step);
    // The timer's steps are forgotten and the task list's stay.
    static void forgetTheTimers(QVector<Step> &steps);
    // The step that takes back a change the task list has just made.
    Step stepOf(const TaskList::Change &change) const;
    // Takes a step of the task list back, and makes one again.
    void takeBack(const Step &step);
    void makeAgain(const Step &step);
    // Whether a step of the task list stays as it is because of that task:
    // one the task list has found in the way of taking the step back, or of
    // making it again. True when there is such a task, which the bottom
    // line then names, the way it does for a name that is added twice.
    bool keptAsItIsBy(const TaskList::Task &twin);
    // What a change to the task list is called in the bottom line, made or
    // taken back.
    QString words(const TaskList::Change &change, bool takenBack) const;
    // The task list is no longer what it was: the current task is settled
    // by its rule, the timer saved, and everyone told, the user in the
    // words given.
    void tasksDiffer(const QString &said);
    // The issues in the task list are others than they were, and not by
    // anything the user did: the current task, whose name was this before,
    // is settled by its rule, and whoever shows the tasks is told. Nothing
    // is said, and there is nothing for undo() to take back.
    void issuesDiffer(const QString &was);
    // Whether the open task of an id is left to where it comes from, and is
    // not Pomo's own to change: an issue, also one that is set aside while
    // its source is switched off. One that is has that said in the bottom
    // line, to whoever just asked for the change.
    bool leftToGitHub(const QString &id);
    // A done mark that GitHub is being told of and has not answered yet: on
    // which issue, and whether the issue is being closed or opened again.
    // And who is to hear how it went.
    struct Telling {
        QString id;
        bool closing = true;
        QVector<std::function<void(bool worked)>> then;
    };
    // Tells GitHub of a done mark on an issue, or of one taken back, and
    // says so in the bottom line. Nothing waits for the answer: `told` is
    // what happens to the task once GitHub has done it, and the task stays
    // as it is until then, and for good when GitHub could not be told,
    // which the bottom line says too. One call is under way for an issue at
    // a time. `then` hears how it went.
    void tellGitHub(const TaskList::Task &issue, bool close, std::function<void()> told,
                    std::function<void(bool worked)> then = {});
    // Where among what GitHub is being told the issue of that id is, or -1.
    int tellingOf(const QString &id) const;
    // What telling GitHub is called in the bottom line while it is under way.
    QString words(const Telling &telling) const;
    // Whether a step is GitHub's to take back and to make again before it is
    // Pomo's: the done mark of an issue.
    bool isGitHubs(const Step &step) const;
    // Where among those steps the latest one of that change to that task
    // is, or -1 when it is not among them: a step that waited for GitHub is
    // found again by it, whatever was done meanwhile.
    static int placeOf(const QVector<Step> &steps, const TaskList::Change &change);
    qint64 idle() const;
    void noteIdle();
    void advance(bool notifyUser = true);
    bool ranOut();
    bool startOverIfANewDayBegan();
    void record(qint64 endedMs, qint64 lengthMs);
    void makeCurrent(const QString &id);
    // Whether a focus phase is under way: running, or paused partway.
    bool focusUnderWay() const;
    // The one rule for a current task that is no longer open: it is kept for
    // as long as the focus phase under way lasts, so the session still has
    // its task to be added to, and with no focus phase under way it is the
    // current task no longer. Asked after every change to the timer and to
    // the task; true when the task was just let go of. Saving and saying so
    // are the caller's.
    bool letGoOfATaskNoLongerOpen();
    void run();
    void wait();
    void failed(bool &flag, bool now);
    void startPhase(Phase phase);
    qint64 remainingMs() const;
    void saveLengths();
    void loadState();
    void loadTimer(const QJsonObject &state);
    bool saveState();
    void notify(const QString &title, const QString &body);
    void changed();

    QString m_settingsFile;
    QString m_stateFile;
    Clock m_clock;
    Clock m_awake;
    Notifier m_notifier;
    TaskList m_tasks;
    Gate m_gate;
    Dismisser m_dismisser;
    Closer m_closer;
    QString m_noted;           // The notification still on the screen.
    qint64 m_waitingSince = 0;
    bool m_advancing = false;
    QTimer m_ticker;
    QTimer m_newDay;

    Phase m_phase = Focus;
    bool m_running = false;
    qint64 m_endMs = 0;        // Clock time the phase ends, while running.
    qint64 m_remainingMs = 0;  // Time left, while paused.
    qint64 m_totalMs = 0;
    int m_completed = 0;
    QString m_taskId;          // The current task, or empty for none.
    int m_cycleLength = 4;
    qint64 m_savedAt = 0;      // Clock time of the last change.
    int m_lengths[3] = {25 * 60000, 5 * 60000, 15 * 60000};
    int m_lastSecond = -1;
    // Both clocks at the last tick, to see one move without the other.
    qint64 m_tickClock = 0, m_tickAwake = 0;
    // Kept as what went wrong rather than as sentences, so the sentences
    // follow a language switch.
    bool m_notifyFailed = false, m_stateUnsaved = false, m_lengthsUnsaved = false;
    QVector<Step> m_undo, m_redo;
    QVector<Telling> m_telling;
    qint64 m_idleMs = 0, m_idleSince = -1;
};
