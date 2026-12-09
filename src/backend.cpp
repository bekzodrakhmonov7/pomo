#include "backend.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QProcess>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <algorithm>
#include <chrono>
#include <cmath>

namespace {

// Desktop notifications go through Omarchy's own sender when it is there:
// the notification then stays until it is answered, and carries a button
// that starts the next phase. Anywhere else notify-send shows a plain one.
// Reports failure so the window can say so.
bool sendNotification(const QString &title, const QString &body, const QString &start) {
    const QString omarchy = QStandardPaths::findExecutable("omarchy-notification-send");
    if (!omarchy.isEmpty())
        return QProcess::startDetached(omarchy, {"--app-name", "Pomo", "-i", "pomo", "-u", "normal", "--sticky",
                                                 title, body, "--action", start, "pomo", "start"});
    const QString notifySend = QStandardPaths::findExecutable("notify-send");
    if (notifySend.isEmpty())
        return false;
    return QProcess::startDetached(notifySend, {"--app-name=Pomo", "--icon=pomo", title, body});
}

// Where the timer survives a restart: $XDG_STATE_HOME/pomo, or beside the
// settings file when one is given, so tests keep theirs in a temporary folder.
QString stateFileFor(const QString &settingsFile) {
    if (!settingsFile.isEmpty())
        return QFileInfo(settingsFile).absolutePath() + "/timer.json";
    QString base = qEnvironmentVariable("XDG_STATE_HOME");
    if (base.isEmpty())
        base = QDir::homePath() + "/.local/state";
    return base + "/pomo/timer.json";
}

// Time the computer has been awake: it stands still through a sleep.
qint64 awakeMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

const qint64 Shortest = 60000, Longest = 180 * 60000;

}  // namespace

Backend::Backend(const QString &settingsFile, Clock clock, Notifier notifier, Clock awake, QObject *parent)
    : QObject(parent),
      m_settingsFile(settingsFile.isEmpty() ? defaultSettingsFile() : settingsFile),
      m_stateFile(stateFileFor(settingsFile)),
      m_clock(clock ? clock : [] { return QDateTime::currentMSecsSinceEpoch(); }),
      m_awake(awake ? awake : clock ? clock : awakeMs),
      m_notifier(notifier ? notifier : [](const QString &title, const QString &body) {
          return sendNotification(title, body, tr("Start"));
      }),
      m_tasks(QFileInfo(m_stateFile).absolutePath(), m_clock) {
    // Only the real notification is one to take down again.
    if (!notifier)
        m_dismisser = [](const QString &title) {
            const QString shell = QStandardPaths::findExecutable("omarchy-shell");
            if (!shell.isEmpty())
                QProcess::startDetached(shell, {"-q", "notifications", "dismiss", title});
        };
    QSettings settings(m_settingsFile, QSettings::IniFormat);
    const char *keys[] = {"focus", "short_break", "long_break"};
    for (int i = 0; i < 3; ++i) {
        // A length that isn't a whole number ("25m", "2.5", nothing) keeps
        // the usual one rather than turning into a minute.
        bool number = false;
        const int minutes = settings.value(QString("minutes/") + keys[i]).toString().trimmed().toInt(&number);
        if (number)
            m_lengths[i] = std::clamp(minutes, 1, 180) * 60000;
    }

    // Focus sessions before the long break.
    bool number = false;
    const int sessions = settings.value("cycle/sessions").toString().trimmed().toInt(&number);
    if (number)
        m_cycleLength = std::clamp(sessions, 1, 12);

    m_totalMs = m_remainingMs = m_lengths[Focus];

    m_ticker.setSingleShot(true);
    connect(&m_ticker, &QTimer::timeout, this, &Backend::tick);

    loadState();
    noteIdle();

    // A Pomo left open overnight starts its day over when the day turns.
    m_newDay.setSingleShot(true);
    connect(&m_newDay, &QTimer::timeout, this, [this] {
        startOverIfANewDayBegan();
        const QDateTime now = QDateTime::currentDateTime();
        QDateTime turn(now.date(), QTime(4, 0, 5));
        if (turn <= now)
            turn = turn.addDays(1);
        m_newDay.start(int(std::min<qint64>(now.msecsTo(turn), 24 * 3600000)));
    });
    m_newDay.start(0);
}

Backend::~Backend() {
    if (m_dismisser && !m_noted.isEmpty())
        m_dismisser(m_noted);
}

QString Backend::defaultSettingsFile() {
    return QDir::homePath() + "/.config/pomo/pomo.conf";
}

QString Backend::historyFile() const {
    return QFileInfo(m_stateFile).absolutePath() + "/history.log";
}

QDate Backend::dayOf(qint64 ms) {
    return QDateTime::fromMSecsSinceEpoch(ms).addSecs(-4 * 3600).date();
}

// Yesterday's sessions are not today's: the first look at the timer on a new
// day finds a fresh cycle, unless a phase is running through the turn.
bool Backend::startOverIfANewDayBegan() {
    if (m_running || m_savedAt <= 0 || dayOf(m_savedAt) == dayOf(m_clock()))
        return false;
    // The task list does not start over with the day, and neither does what
    // can be taken back of it.
    forgetTheTimers(m_undo);
    forgetTheTimers(m_redo);
    m_completed = 0;
    startPhase(Focus);
    return true;
}

void Backend::record(qint64 endedMs, qint64 lengthMs) {
    QDir().mkpath(QFileInfo(historyFile()).absolutePath());
    QFile file(historyFile());
    if (!file.open(QIODevice::Append))
        return;
    QByteArray line = QDateTime::fromMSecsSinceEpoch(endedMs).toString(Qt::ISODate).toUtf8() + '\t'
                      + QByteArray::number(lengthMs / 60000);
    // A session of no task is written as it always was. One of a task has
    // the task's name, so the file reads on its own, and then its id, which
    // is what the stats count by.
    const TaskList::Task task = m_tasks.task(m_taskId);
    if (!task.id.isEmpty())
        line += '\t' + task.name.toUtf8() + '\t' + task.id.toUtf8();
    file.write(line + '\n');
    // The line is in the file before anyone is told: what a row of the task
    // list says its task has taken is read from there.
    file.close();
    emit tasksChanged();
}

void Backend::setTask(const QString &name) {
    // A name with nothing in it finds no task, which clears the current one.
    makeCurrent(m_tasks.findOrAdd(name).id);
}

void Backend::pickTask(const QString &id) {
    const TaskList::Task task = m_tasks.task(id);
    if (!task.id.isEmpty() && task.state == TaskList::Open)
        makeCurrent(task.id);
}

void Backend::makeCurrent(const QString &id) {
    if (id == m_taskId)
        return;
    m_taskId = id;
    saveState();
    emit stateChanged();
    emit tasksChanged();
}

void Backend::markDone(const QString &id) {
    markDone(id, {});
}

void Backend::markDone(const QString &id, std::function<void(bool done)> then) {
    const auto mark = [this, id] {
        const TaskList::Change change = m_tasks.markDone(id);
        if (change.kind == TaskList::Change::Nothing)
            return;
        remember(stepOf(change));
        tasksDiffer(words(change, false));
    };
    // An issue marked done is an issue closed on GitHub: the mark is made
    // when GitHub has been told, and not before.
    const TaskList::Task task = m_tasks.task(id);
    if (m_closer && task.state == TaskList::Open && task.source == TaskList::GitHub) {
        tellGitHub(task, true, mark, std::move(then));
        return;
    }
    // With nobody to tell GitHub, an issue is not Pomo's to mark.
    const bool refused = leftToGitHub(id);
    if (!refused)
        mark();
    if (then)
        then(!refused);
}

QString Backend::addTask(const QString &name) {
    const TaskList::Task known = m_tasks.named(name);
    if (!known.id.isEmpty()) {
        emit announced(tr("Already in the task list: %1").arg(known.name));
        return known.id;
    }
    const TaskList::Task task = m_tasks.findOrAdd(name);
    if (!task.id.isEmpty())
        tasksDiffer(tr("Added: %1").arg(task.name));
    return task.id;
}

QString Backend::nameToRename(const QString &id) {
    return !leftToGitHub(id) && m_tasks.changeable(id) ? m_tasks.task(id).name : QString();
}

QString Backend::renameTask(const QString &id, const QString &name) {
    const TaskList::Change change = m_tasks.rename(id, name);
    if (change.kind != TaskList::Change::Nothing) {
        remember(stepOf(change));
        tasksDiffer(words(change, false));
        return id;
    }
    // Where the name was refused because another open task has it, that is
    // the task to look at.
    const TaskList::Task twin = m_tasks.named(name);
    if (!m_tasks.changeable(id) || twin.id.isEmpty() || twin.id == id)
        return {};
    emit announced(tr("Already in the task list: %1").arg(twin.name));
    return twin.id;
}

void Backend::removeTask(const QString &id) {
    if (leftToGitHub(id))
        return;
    const TaskList::Change change = m_tasks.remove(id);
    if (change.kind == TaskList::Change::Nothing)
        return;
    remember(stepOf(change));
    tasksDiffer(words(change, false));
}

bool Backend::leftToGitHub(const QString &id) {
    const TaskList::Task task = m_tasks.task(id);
    // An issue set aside with its source is as open on GitHub as it was.
    const bool open = task.state == TaskList::Open || task.state == TaskList::Aside;
    if (task.id.isEmpty() || !open || task.source != TaskList::GitHub)
        return false;
    emit announced(tr("Issues are changed on GitHub"));
    return true;
}

void Backend::setCloser(Closer closer) {
    m_closer = std::move(closer);
    // What the one before was still to answer has nobody left to answer it.
    m_telling.clear();
}

void Backend::tellGitHub(const TaskList::Task &issue, bool close, std::function<void()> told,
                         std::function<void(bool worked)> then) {
    // One call for an issue at a time: asked for again while GitHub is
    // still being told, nothing more is started, and whoever asked hears
    // how the call that is under way went.
    const bool underWay = tellingOf(issue.id) >= 0;
    if (!underWay)
        m_telling.append({issue.id, close, {}});
    Telling &telling = m_telling[tellingOf(issue.id)];
    if (then)
        telling.then.append(std::move(then));
    emit announced(words(telling));
    if (underWay)
        return;
    m_closer(issue, close, [this, id = issue.id, close, told = std::move(told)](bool worked) {
        const int at = tellingOf(id);
        if (at < 0)
            return;
        const Telling answered = m_telling.takeAt(at);
        // GitHub is what says whether an issue is closed. Where it could
        // not be told, the task stays as it was.
        if (worked)
            told();
        else
            emit announced((close ? tr("Couldn't close on GitHub: %1") : tr("Couldn't reopen on GitHub: %1"))
                               .arg(m_tasks.task(id).name));
        for (const auto &hear : answered.then)
            hear(worked);
    });
}

int Backend::tellingOf(const QString &id) const {
    for (int at = 0; at < m_telling.size(); ++at) {
        if (m_telling[at].id == id)
            return at;
    }
    return -1;
}

QString Backend::words(const Telling &telling) const {
    return (telling.closing ? tr("Closing on GitHub: %1") : tr("Reopening on GitHub: %1"))
        .arg(m_tasks.task(telling.id).name);
}

void Backend::takeIssues(const QVector<TaskList::Issue> &answer, const QSet<QString> &unsure) {
    const QString name = task();
    if (!m_tasks.takeIssues(answer, unsure))
        return;
    // The answer may have overtaken a done mark: one that is there to take
    // back, of an issue that was opened again on GitHub and is open here
    // now, or one that is there to make again, of an issue that has left
    // the task list since. Neither is Ctrl+Z's any more: taken back or made
    // again, it would have GitHub told what GitHub told Pomo.
    const auto forgetMarksNotLeft = [this](QVector<Step> &steps, TaskList::State left) {
        steps.erase(std::remove_if(steps.begin(), steps.end(), [&](const Step &step) {
            return !step.ofTheTimer && step.change.kind == TaskList::Change::MarkedDone
                   && m_tasks.task(step.change.id).state != left;
        }), steps.end());
    };
    forgetMarksNotLeft(m_undo, TaskList::Done);
    forgetMarksNotLeft(m_redo, TaskList::Open);
    issuesDiffer(name);
}

void Backend::switchGitHub(bool on) {
    const QString name = task();
    if (m_tasks.switchGitHub(on))
        issuesDiffer(name);
}

void Backend::issuesDiffer(const QString &was) {
    // The current task may be an issue that just left the task list: it is
    // kept or let go of by the rule for a task that is no longer open.
    letGoOfATaskNoLongerOpen();
    // Mostly the rows change and nothing else, and then nobody is told the
    // timer was touched. With no current task after it, or another title
    // for the current task, what the timer says it is for has changed.
    if (task() != was) {
        saveState();
        emit stateChanged();
    }
    emit tasksChanged();
}

Backend::Step Backend::stepOf(const TaskList::Change &change) const {
    Step step;
    step.ofTheTimer = false;
    step.change = change;
    step.wasCurrent = change.id == m_taskId && m_tasks.task(change.id).state != TaskList::Open;
    return step;
}

void Backend::takeBack(const Step &step) {
    m_tasks.takeBack(step.change);
    // Its place as the current task comes back with it, unless another task
    // has that place by now.
    if (step.wasCurrent && m_taskId.isEmpty())
        m_taskId = step.change.id;
    tasksDiffer(words(step.change, true));
}

void Backend::makeAgain(const Step &step) {
    m_tasks.makeAgain(step.change);
    m_undo.append(stepOf(step.change));
    tasksDiffer(words(step.change, false));
}

QString Backend::words(const TaskList::Change &change, bool takenBack) const {
    const QString name = m_tasks.task(change.id).name;
    switch (change.kind) {
    case TaskList::Change::MarkedDone: return (takenBack ? tr("Open again: %1") : tr("Done: %1")).arg(name);
    case TaskList::Change::Renamed: return (takenBack ? tr("Renamed back: %1") : tr("Renamed: %1")).arg(name);
    case TaskList::Change::Removed: return (takenBack ? tr("Back in the task list: %1") : tr("Removed: %1")).arg(name);
    case TaskList::Change::Nothing: break;
    }
    return {};
}

void Backend::tasksDiffer(const QString &said) {
    letGoOfATaskNoLongerOpen();
    saveState();
    emit stateChanged();
    emit tasksChanged();
    emit announced(said);
}

bool Backend::focusUnderWay() const {
    return m_phase == Focus && (m_running || remainingMs() < m_totalMs);
}

bool Backend::letGoOfATaskNoLongerOpen() {
    if (m_taskId.isEmpty() || m_tasks.task(m_taskId).state == TaskList::Open || focusUnderWay())
        return false;
    m_taskId.clear();
    return true;
}

// What each task took, given the history its sessions are in and the task
// list that says which task a session is of and what the task is called now.
static QVector<Backend::TaskTotal> totalsOf(const QString &historyFile, const TaskList &tasks) {
    using TaskTotal = Backend::TaskTotal;
    QVector<TaskTotal> totals;
    QFile file(historyFile);
    if (!file.open(QIODevice::ReadOnly))
        return totals;
    int line = 0;
    while (!file.atEnd()) {
        const QList<QByteArray> fields = file.readLine(1024).trimmed().split('\t');
        if (!QDateTime::fromString(QString::fromUtf8(fields.value(0)), Qt::ISODate).isValid())
            continue;
        const QString name = TaskList::tidy(QString::fromUtf8(fields.value(2)));
        QString id = QString::fromUtf8(fields.value(3)).trimmed();
        // A session counts for the task of its id. One written before Pomo
        // kept a task list has a name and no id: it counts for the task that
        // name became, the local task that was added under it, and under
        // the name alone where there never was one.
        if (id.isEmpty() && !name.isEmpty())
            id = tasks.addedUnder(name).id;
        auto it = std::find_if(totals.begin(), totals.end(), [&](const TaskTotal &t) {
            return t.id == id && (!id.isEmpty() || t.task == name);
        });
        if (it == totals.end())
            it = totals.insert(totals.end(), TaskTotal{id, name, 0, 0});
        it->task = name;
        ++it->sessions;
        it->minutes += std::clamp(fields.value(1).toInt(), 0, 180);
        it->latest = ++line;
    }
    // A task goes by the name it has now. One the list doesn't know keeps
    // the name its last session was written with.
    for (TaskTotal &total : totals) {
        const TaskList::Task task = tasks.task(total.id);
        if (!task.id.isEmpty())
            total.task = task.name;
    }
    std::stable_sort(totals.begin(), totals.end(),
                     [](const TaskTotal &a, const TaskTotal &b) { return a.minutes > b.minutes; });
    return totals;
}

QVector<Backend::TaskTotal> Backend::taskTotals(const QString &stateDirectory) {
    return totalsOf(stateDirectory + "/history.log", TaskList(stateDirectory));
}

// The rows of a task list, given the history its sessions are in and the id
// of the current task. Their order is worked out here each time and kept
// nowhere: the current task; then the tasks with a finished focus session,
// the one whose latest session is the latest of all first; then the tasks
// with none, as the list gives them, which is in the order they were added.
static QVector<Backend::TaskRow> rowsOf(const QString &historyFile, const TaskList &tasks, const QString &currentId) {
    const QVector<Backend::TaskTotal> totals = totalsOf(historyFile, tasks);
    struct Ranked { Backend::TaskRow row; int latest; };
    QVector<Ranked> ranked;
    for (const TaskList::Task &task : tasks.open()) {
        const auto total = std::find_if(totals.begin(), totals.end(),
                                        [&](const Backend::TaskTotal &total) { return total.id == task.id; });
        const Backend::TaskTotal taken = total == totals.end() ? Backend::TaskTotal() : *total;
        ranked.append({{task, taken.sessions, taken.minutes, task.id == currentId}, taken.latest});
    }
    // A task with no session has no latest one, and sorts as it stood.
    std::stable_sort(ranked.begin(), ranked.end(), [](const Ranked &a, const Ranked &b) {
        return a.row.current != b.row.current ? a.row.current : a.latest > b.latest;
    });
    QVector<Backend::TaskRow> rows;
    for (const Ranked &one : ranked)
        rows.append(one.row);
    return rows;
}

QVector<Backend::TaskRow> Backend::taskRows() const {
    return rowsOf(historyFile(), m_tasks, m_taskId);
}

QVector<Backend::TaskRow> Backend::taskRows(const QString &stateDirectory, bool gitHub) {
    QFile saved(stateDirectory + "/timer.json");
    const QString currentId = saved.open(QIODevice::ReadOnly)
        ? QJsonDocument::fromJson(saved.readAll()).object().value("taskId").toString() : QString();
    TaskList tasks(stateDirectory);
    tasks.switchGitHub(gitHub);
    return rowsOf(stateDirectory + "/history.log", tasks, currentId);
}

Backend::Stats Backend::stats(const QString &historyFile, qint64 now) {
    Stats stats;
    QFile file(historyFile);
    if (!file.open(QIODevice::ReadOnly))
        return stats;
    const QDate today = dayOf(now);
    while (!file.atEnd()) {
        const QList<QByteArray> fields = file.readLine(1024).trimmed().split('\t');
        const QDateTime ended = QDateTime::fromString(QString::fromUtf8(fields.value(0)), Qt::ISODate);
        if (!ended.isValid())
            continue;
        const int minutes = std::clamp(fields.value(1).toInt(), 0, 180);
        const qint64 ago = dayOf(ended.toMSecsSinceEpoch()).daysTo(today);
        ++stats.all;
        stats.allMinutes += minutes;
        if (ago >= 0 && ago < 7) {
            ++stats.week;
            stats.weekMinutes += minutes;
        }
        if (ago == 0) {
            ++stats.today;
            stats.todayMinutes += minutes;
        }
    }
    return stats;
}

// Picks up where the last Pomo left off.
void Backend::loadState() {
    QFile file(m_stateFile);
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QJsonObject state = QJsonDocument::fromJson(file.readAll()).object();
    if (state.isEmpty())
        return;
    // The current task outlives a timer that can't be read, and a new day.
    // It is there before the timer is, so a session that ended while Pomo
    // was closed is still written down for it.
    m_taskId = m_tasks.task(state.value("taskId").toString()).id;
    // One named before Pomo kept a task list is in the file by its name
    // alone. It is taken into the list here, once: the timer is saved again
    // with the id, and the id is what finds the task from then on.
    const bool named = m_taskId.isEmpty();
    if (named)
        m_taskId = m_tasks.findOrAdd(state.value("task").toString()).id;
    loadTimer(state);
    // A task marked done in a focus phase that this start finds over, or
    // gone with yesterday, is the current task no longer.
    const bool letGo = letGoOfATaskNoLongerOpen();
    if ((named && !m_taskId.isEmpty()) || letGo)
        saveState();
}

// A phase that ran out while Pomo was closed counts as done, and the next one
// waits, paused, as it would have.
void Backend::loadTimer(const QJsonObject &state) {
    const int phase = state.value("phase").toInt(-1);
    const qint64 totalMs = qint64(state.value("totalMs").toDouble());
    if (phase < Focus || phase > LongBreak || totalMs < Shortest || totalMs > Longest)
        return;

    // A file from before Pomo noted the time says when by its own date.
    m_savedAt = qint64(state.value("savedAt").toDouble());
    if (m_savedAt <= 0)
        m_savedAt = QFileInfo(m_stateFile).lastModified().toMSecsSinceEpoch();
    const bool newDay = dayOf(m_savedAt) != dayOf(m_clock());

    m_phase = Phase(phase);
    m_totalMs = totalMs;
    m_completed = std::max(0, state.value("completed").toInt());
    // Running with no end time can't be counted down, so it waits instead.
    m_running = state.value("running").toBool() && state.value("endsAt").toDouble() > 0;
    if (m_running) {
        m_endMs = qint64(state.value("endsAt").toDouble());
        // An end time further away than the phase is long can't be right.
        if (m_endMs - m_clock() > m_totalMs)
            m_endMs = m_clock() + m_totalMs;
        if (remainingMs() <= 0) {
            advance(false);
            if (newDay) {
                m_completed = 0;
                startPhase(Focus);
            }
            return;
        }
        run();
    } else if (newDay) {
        m_completed = 0;
        m_phase = Focus;
        m_totalMs = m_remainingMs = m_lengths[Focus];
    } else {
        m_remainingMs = std::clamp<qint64>(qint64(state.value("remainingMs").toDouble()), 0, m_totalMs);
        // A phase that hasn't begun is as long as pomo.conf says now, which
        // may not be what it said when the phase was lined up.
        if (m_remainingMs == 0 || m_remainingMs == m_totalMs)
            m_totalMs = m_remainingMs = m_lengths[m_phase];
    }
    m_lastSecond = remaining();
}

bool Backend::saveState() {
    QDir().mkpath(QFileInfo(m_stateFile).absolutePath());
    const QJsonObject state{
        {"phase", int(m_phase)},
        {"running", m_running},
        {"endsAt", double(m_running ? m_endMs : 0)},
        {"remainingMs", double(remainingMs())},
        {"totalMs", double(m_totalMs)},
        {"completed", m_completed},
        {"savedAt", double(m_savedAt)},
        // The current task by its id; its name goes along for `pomo task`
        // to print while Pomo is closed.
        {"taskId", m_taskId},
        {"task", task()},
    };
    QSaveFile file(m_stateFile);
    const QByteArray json = QJsonDocument(state).toJson(QJsonDocument::Compact);
    const bool saved = file.open(QIODevice::WriteOnly) && file.write(json) == json.size() && file.commit();
    failed(m_stateUnsaved, !saved);
    return saved;
}

// What went wrong, a line each, in the language of the moment.
QString Backend::error() const {
    QStringList lines;
    if (m_notifyFailed)
        lines << tr("Couldn't show a notification: notify-send is missing.");
    if (m_stateUnsaved)
        lines << tr("Couldn't save the timer: %1 can't be written.").arg(m_stateFile);
    if (m_lengthsUnsaved)
        lines << tr("Couldn't save the settings: %1 can't be written.").arg(m_settingsFile);
    return lines.join('\n');
}

void Backend::failed(bool &flag, bool now) {
    if (flag == now)
        return;
    flag = now;
    emit errorChanged();
}

// Starts counting toward m_endMs.
void Backend::run() {
    m_running = true;
    m_tickClock = m_clock();
    m_tickAwake = m_awake();
    wait();
}

// Wakes for the next tick just as the shown second turns, so the window and
// the bar change together, with one wake a second rather than five.
void Backend::wait() {
    m_ticker.start(int(std::clamp<qint64>(remainingMs() % 1000 + 10, 20, 1000)));
}

// True when the running phase is over and has now been counted. Whatever
// was pressed in the moment before the next tick was aimed at the phase
// that just ended, so it is dropped rather than spent on the next one.
bool Backend::ranOut() {
    if (!m_running || remainingMs() > 0)
        return false;
    advance();
    return true;
}

QString Backend::phaseName() const {
    switch (m_phase) {
    case ShortBreak: return tr("Short break");
    case LongBreak: return tr("Long break");
    default: return tr("Focus");
    }
}

qint64 Backend::remainingMs() const {
    return m_running ? std::max<qint64>(0, m_endMs - m_clock()) : m_remainingMs;
}

// Whole seconds rounded up, so the display reads 25:00 at the start and
// reaches 0:00 only when the phase is actually over.
int Backend::remaining() const {
    return int((remainingMs() + 999) / 1000);
}

double Backend::progress() const {
    return m_totalMs > 0 ? 1.0 - double(remainingMs()) / double(m_totalMs) : 0.0;
}

void Backend::changed() {
    // Whoever touched the timer has seen that the phase was over.
    if (!m_advancing) {
        m_waitingSince = 0;
        if (m_dismisser && !m_noted.isEmpty())
            m_dismisser(m_noted);
        m_noted.clear();
    }
    m_savedAt = m_clock();
    noteIdle();
    // The focus phase a done task was kept for may be the one just ended.
    const bool letGo = letGoOfATaskNoLongerOpen();
    saveState();
    m_lastSecond = remaining();
    emit stateChanged();
    emit remainingChanged();
    if (letGo)
        emit tasksChanged();
}

void Backend::toggle() {
    if (ranOut())
        return;
    // Space on a timer left from yesterday brings up today's, to be started
    // with the next press.
    if (startOverIfANewDayBegan())
        return;
    // What was undone of the timer belonged to it as it stood before this.
    forgetTheTimers(m_redo);
    if (m_running) {
        m_remainingMs = remainingMs();
        m_running = false;
        m_ticker.stop();
    } else {
        m_endMs = m_clock() + m_remainingMs;
        run();
    }
    changed();
}

void Backend::tick() {
    if (!m_running)
        return;
    // How far the system time moved beyond the time the computer was awake.
    const qint64 clock = m_clock(), awake = m_awake();
    const qint64 apart = (clock - m_tickClock) - (awake - m_tickAwake);
    m_tickClock = clock;
    m_tickAwake = awake;
    if (apart >= 60000 && m_phase == Focus && m_endMs > clock - apart) {
        // The computer slept through focus. Nobody was focusing, so the
        // phase waits where it was when the lid closed. A break is left
        // to run out: time away is what a break is.
        m_remainingMs = m_endMs - (clock - apart);
        m_running = false;
        m_ticker.stop();
        changed();
        return;
    }
    if (apart <= -2000) {
        // The system time was set back, which would leave more time than
        // the phase has; the phase ends when it would have.
        m_endMs += apart;
        saveState();
    }
    if (remainingMs() <= 0) {
        advance();
        return;
    }
    if (remaining() != m_lastSecond) {
        m_lastSecond = remaining();
        emit remainingChanged();
    }
    wait();
}

// A phase ran out: count it, line up the next one paused, so a break never
// starts while nobody is at the desk, and tell the user.
void Backend::advance(bool notifyUser) {
    const Phase finished = m_phase;
    // Noticed a minute or more after the fact, the computer was asleep, and
    // nobody is waiting for an alarm any more.
    const bool onTime = notifyUser && m_clock() - m_endMs < 60000;
    Phase next = Focus;
    if (finished == Focus) {
        ++m_completed;
        record(m_endMs, m_totalMs);
        next = m_completed % m_cycleLength == 0 ? LongBreak : ShortBreak;
    }
    // A phase that ended by itself is settled: undo doesn't reach behind it
    // to take a counted session back. What was done to the task list is not
    // the phase's, and can be taken back after it as before.
    forgetTheTimers(m_undo);
    forgetTheTimers(m_redo);
    // The phase changes before the notification goes out, so whatever kept
    // the desktop quiet for focus has heard that focus is over by then.
    m_waitingSince = notifyUser ? std::min(m_endMs, m_clock()) : 0;
    m_advancing = true;
    startPhase(next);
    m_advancing = false;
    if (!notifyUser)
        return;
    if (finished == Focus)
        notify(next == LongBreak ? tr("Time for a long break") : tr("Time for a break"),
               tr("Focus session done. Take %n minutes off.", "", m_lengths[next] / 60000));
    else
        notify(tr("Time to focus"), tr("Break's over. Press Space in Pomo to start."));
    if (onTime)
        emit timeUp(finished);
}

void Backend::startPhase(Phase phase) {
    m_phase = phase;
    m_running = false;
    m_ticker.stop();
    m_totalMs = m_remainingMs = m_lengths[phase];
    changed();
}

void Backend::notify(const QString &title, const QString &body) {
    // The gate may send it later, by when this timer could be gone.
    auto send = [self = QPointer<Backend>(this), title, body] {
        if (!self)
            return;
        // Answered before it could be shown, it is no longer news.
        if (!self->waiting())
            return;
        self->failed(self->m_notifyFailed, !self->m_notifier(title, body));
        self->m_noted = title;
    };
    if (m_gate)
        m_gate(send);
    else
        send();
}

void Backend::skip() {
    if (ranOut())
        return;
    remember();
    // Skipping focus doesn't count it as done.
    if (m_phase == Focus)
        startPhase(m_completed % m_cycleLength == m_cycleLength - 1 ? LongBreak : ShortBreak);
    else
        startPhase(Focus);
}

void Backend::reset() {
    if (ranOut())
        return;
    remember();
    startPhase(m_phase);
}

void Backend::newCycle() {
    if (ranOut())
        return;
    remember();
    m_completed = 0;
    startPhase(Focus);
}

// Changes the length of the current kind of phase, keeping the time already
// spent, and remembers it for next time.
void Backend::adjust(int minutes) {
    if (ranOut())
        return;
    // Never shorter than the time already spent, so a held - ends the phase
    // and leaves its length at what was worked, not at a minute.
    const qint64 spent = m_totalMs - remainingMs();
    qint64 length = std::clamp<qint64>(m_totalMs + qint64(minutes) * 60000, Shortest, Longest);
    if (minutes < 0)
        length = std::max(length, std::min(m_totalMs, (spent + 59999) / 60000 * 60000));
    const qint64 delta = length - m_totalMs;
    if (delta == 0)
        return;
    remember(false);
    m_lengths[m_phase] = int(length);
    m_totalMs = length;
    // At least one second remains, so the phase finishes through the normal
    // path with its notification.
    if (m_running)
        m_endMs = std::max(m_endMs + delta, m_clock() + 1000);
    else
        m_remainingMs = std::max<qint64>(m_remainingMs + delta, 1000);
    saveLengths();
    changed();
}

void Backend::saveLengths() {
    // QSettings writes through a temporary file and renames it into place.
    QSettings settings(m_settingsFile, QSettings::IniFormat);
    settings.setValue("minutes/focus", m_lengths[Focus] / 60000);
    settings.setValue("minutes/short_break", m_lengths[ShortBreak] / 60000);
    settings.setValue("minutes/long_break", m_lengths[LongBreak] / 60000);
    settings.sync();
    failed(m_lengthsUnsaved, settings.status() != QSettings::NoError);
}

// How long the timer has stood still, in all, since Pomo started.
qint64 Backend::idle() const {
    return m_idleMs + (m_idleSince < 0 ? 0 : m_clock() - m_idleSince);
}

void Backend::noteIdle() {
    const qint64 now = m_clock();
    if (!m_running && m_idleSince < 0) {
        m_idleSince = now;
    } else if (m_running && m_idleSince >= 0) {
        m_idleMs += now - m_idleSince;
        m_idleSince = -1;
    }
}

Backend::Snapshot Backend::snapshot() const {
    Snapshot s{m_phase, m_endMs, remainingMs(), m_totalMs, m_completed, m_running, {}, idle(), true, {}};
    std::copy(std::begin(m_lengths), std::end(m_lengths), s.lengths);
    if (m_tasks.task(m_taskId).state != TaskList::Open)
        s.keptTask = m_taskId;
    return s;
}

void Backend::restore(const Snapshot &s) {
    // A timer that was running kept counting only while it ran: time it has
    // stood still since, paused or reset, wasn't worked.
    const qint64 left = s.running ? std::max<qint64>(s.endMs + idle() - s.idleMs - m_clock(), 1000)
                                  : s.remainingMs;
    m_phase = s.phase;
    m_totalMs = s.totalMs;
    m_completed = s.completed;
    // Taking back a new length leaves a paused timer paused.
    if (s.stops)
        m_running = s.running;
    const bool lengthsChanged = !std::equal(std::begin(m_lengths), std::end(m_lengths), s.lengths);
    std::copy(s.lengths, s.lengths + 3, m_lengths);
    if (m_running) {
        m_endMs = m_clock() + left;
        run();
    } else {
        m_remainingMs = left;
        m_ticker.stop();
    }
    if (lengthsChanged)
        saveLengths();
    // The task the phase had kept is let go of again by changed() where the
    // timer that comes back is not that phase under way.
    const bool regained = !s.keptTask.isEmpty() && m_taskId.isEmpty()
                          && m_tasks.task(s.keptTask).state != TaskList::Open;
    if (regained)
        m_taskId = s.keptTask;
    changed();
    if (regained)
        emit tasksChanged();
}

void Backend::remember(bool stops) {
    Step step;
    step.timer = snapshot();
    step.timer.stops = stops;
    remember(step);
}

void Backend::remember(const Step &step) {
    m_undo.append(step);
    if (m_undo.size() > 100)
        m_undo.removeFirst();
    m_redo.clear();
}

void Backend::forgetTheTimers(QVector<Step> &steps) {
    steps.erase(std::remove_if(steps.begin(), steps.end(), [](const Step &step) { return step.ofTheTimer; }),
                steps.end());
}

bool Backend::isGitHubs(const Step &step) const {
    return m_closer && !step.ofTheTimer && step.change.kind == TaskList::Change::MarkedDone
           && m_tasks.task(step.change.id).source == TaskList::GitHub;
}

int Backend::placeOf(const QVector<Step> &steps, const TaskList::Change &change) {
    for (int at = steps.size() - 1; at >= 0; --at) {
        if (!steps[at].ofTheTimer && steps[at].change.kind == change.kind && steps[at].change.id == change.id)
            return at;
    }
    return -1;
}

bool Backend::keptAsItIsBy(const TaskList::Task &twin) {
    if (twin.id.isEmpty())
        return false;
    // A step was just forgotten, which may have been the last there was.
    emit stateChanged();
    emit announced(tr("Already in the task list: %1").arg(twin.name));
    return true;
}

void Backend::undo() {
    if (ranOut() || m_undo.isEmpty())
        return;
    // An issue is open again when GitHub has opened it. Its step stays
    // where it is until then, and for good when GitHub could not be told:
    // asked for again meanwhile, GitHub is not told a second time. Nothing
    // else waits for GitHub: a step of the timer's, or of a local task,
    // that was made since is taken back at once.
    if (isGitHubs(m_undo.last())) {
        const Step last = m_undo.last();
        tellGitHub(m_tasks.task(last.change.id), false, [this, last] {
            // It is there to make again only if it is still the latest
            // step: whatever was done meanwhile is the latest thing now,
            // and nothing is made again past that.
            const int at = placeOf(m_undo, last.change);
            if (at >= 0) {
                m_undo.removeAt(at);
                if (at == m_undo.size())
                    m_redo.append(last);
            }
            takeBack(last);
        });
        return;
    }
    const Step back = m_undo.takeLast();
    if (!back.ofTheTimer) {
        // A step that a task's name is in the way of is forgotten there and
        // then: the one before it is next.
        if (!keptAsItIsBy(m_tasks.inTheWayOfTakingBack(back.change))) {
            m_redo.append(back);
            takeBack(back);
        }
        return;
    }
    Step now;
    now.timer = snapshot();
    now.timer.stops = back.timer.stops;
    m_redo.append(now);
    restore(back.timer);
}

void Backend::redo() {
    if (ranOut() || m_redo.isEmpty())
        return;
    // And done again when GitHub has closed it once more.
    if (isGitHubs(m_redo.last())) {
        const Step next = m_redo.last();
        tellGitHub(m_tasks.task(next.change.id), true, [this, next] {
            const int at = placeOf(m_redo, next.change);
            if (at >= 0)
                m_redo.removeAt(at);
            makeAgain(next);
        });
        return;
    }
    const Step forth = m_redo.takeLast();
    if (!forth.ofTheTimer) {
        if (!keptAsItIsBy(m_tasks.inTheWayOfMakingAgain(forth.change)))
            makeAgain(forth);
        return;
    }
    Step now;
    now.timer = snapshot();
    now.timer.stops = forth.timer.stops;
    m_undo.append(now);
    restore(forth.timer);
}
