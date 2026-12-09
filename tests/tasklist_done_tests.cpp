#include "rig.h"

// Marking a task done in the window, and the one order in which Ctrl+Z
// takes the timer's and the task list's actions back.
class TaskListDoneTests : public PomoTest {
    Q_OBJECT

private slots:
    void xMarksTheTaskUnderTheCursorDone()
    {
        // Three tasks and no current task. The second row's has a finished
        // focus session, and the first row's a later one, which is what has
        // them in these rows.
        Window w([](Rig &rig) {
            finish(rig, "Problem set 2");
            finish(rig, "Lecture 3");
            rig.backend->setTask("Read chapter 4");
            rig.backend->setTask("");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Problem set 2", "Read chapter 4"}));

        // X on the second row: the task leaves the task list at once, the
        // cursor is on the task that came after it, and the bottom line says
        // what was done.
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Read chapter 4"}));
        QCOMPARE(w.status(), QString("Done: Problem set 2"));
        QTRY_COMPARE(w.names("cursor"), QStringList{"Read chapter 4"});
        QCOMPARE(w.view(), QString("tasks"));
        // `pomo tasks` lists it no longer, and the stats still have what it
        // took.
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Read chapter 4"}));
        QCOMPARE(sessionsByTask(w.rig), (QStringList{"Lecture 3: 1", "Problem set 2: 1"}));

        // Under the shortcuts the task list's keys are off, X too.
        QTest::keyClick(w.window, Qt::Key_Question);
        QTest::keyClick(w.window, Qt::Key_X);
        QTest::keyClick(w.window, Qt::Key_Question);
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Read chapter 4"}));

        // On the last row, the cursor goes up to the row that is the last
        // one now.
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), QStringList{"Lecture 3"});
        QCOMPARE(w.status(), QString("Done: Read chapter 4"));
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lecture 3"});

        // After the only row there is nothing left to do, and nothing for X
        // to mark.
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), QStringList());
        QVERIFY(item(w.window->contentItem(), "empty")->isVisible());
        QTest::keyClick(w.window, Qt::Key_M);
        QCOMPARE(w.status(), QString("Alarm off"));
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(w.status(), QString("Alarm off"));
        QCOMPARE(sessionsByTask(w.rig), (QStringList{"Lecture 3: 1", "Problem set 2: 1"}));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void xInTheTimersViewMarksTheCurrentTaskDone()
    {
        // Two tasks, the second the current one, and nothing under way.
        Window w([](Rig &rig) {
            rig.backend->setTask("Lecture 3");
            rig.backend->setTask("Problem set 2");
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("timer"));
        QQuickItem *task = item(w.window->contentItem(), "task");
        QTRY_VERIFY(task->isVisible());
        QCOMPARE(task->property("text").toString(), QString("Problem set 2"));

        // The current task is done, and with no focus phase under way it is
        // the current task no longer. The timer's view stays up.
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(w.status(), QString("Done: Problem set 2"));
        QCOMPARE(w.rig.backend->task(), QString());
        QVERIFY(!task->isVisible());
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Lecture 3"});
        QCOMPARE(w.view(), QString("timer"));
        QVERIFY(!w.rig.backend->running());

        // With no current task there is nothing for X to mark.
        QTest::keyClick(w.window, Qt::Key_M);
        QCOMPARE(w.status(), QString("Alarm off"));
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(w.status(), QString("Alarm off"));
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Lecture 3"});

        // The focus session that follows is added to no task, and the task
        // list shows what is left to do, none of it current.
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(25 * 60000);
        QCOMPARE(sessionsByTask(w.rig), QStringList{"(no task): 1"});
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names(), QStringList{"Lecture 3"});
        QCOMPARE(w.names("current"), QStringList());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aTaskMarkedDoneInAFocusPhaseStaysCurrentUntilThePhaseIsOver()
    {
        // Four tasks, the last the current one, and a focus phase that has
        // run for ten minutes.
        Window w([](Rig &rig) {
            for (const char *name : {"Lecture 3", "Read chapter 4", "Essay outline", "Problem set 2"})
                rig.backend->setTask(name);
            rig.backend->toggle();
            rig.pass(10 * 60000);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QCOMPARE(w.view(), QString("timer"));
        QQuickItem *task = item(w.window->contentItem(), "task");
        QTRY_VERIFY(task->isVisible());

        // Marked done while the phase runs, it has left the task list and is
        // still what the session under way is for.
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(w.status(), QString("Done: Problem set 2"));
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Read chapter 4", "Essay outline"}));
        QCOMPARE(w.rig.backend->task(), QString("Problem set 2"));
        QVERIFY(task->isVisible());
        QCOMPARE(task->property("text").toString(), QString("Problem set 2"));

        // The phase runs out: the session is added to the task, and after
        // that there is no current task.
        w.rig.pass(15 * 60000);
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Problem set 2: 1"});
        QCOMPARE(w.rig.backend->task(), QString());
        QVERIFY(!task->isVisible());

        // A phase paused partway is under way as well, and a skip is the
        // other way for it to be over. A skipped session is added nowhere.
        QTest::keyClick(w.window, Qt::Key_S);
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QTest::keyClick(w.window, Qt::Key_Return);
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(5 * 60000);
        QTest::keyClick(w.window, Qt::Key_Space);
        QVERIFY(!w.rig.backend->running());
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(w.status(), QString("Done: Lecture 3"));
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Read chapter 4", "Essay outline"}));
        QCOMPARE(w.rig.backend->task(), QString("Lecture 3"));
        QTest::keyClick(w.window, Qt::Key_S);
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        QCOMPARE(w.rig.backend->task(), QString());
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Problem set 2: 1"});

        // A break is not a focus phase: a task marked done while one runs
        // stops being the current task at once.
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Read chapter 4"});
        QTest::keyClick(w.window, Qt::Key_Return);
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(60000);
        QVERIFY(w.rig.backend->running());
        QCOMPARE(w.rig.backend->task(), QString("Read chapter 4"));
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(w.status(), QString("Done: Read chapter 4"));
        QCOMPARE(w.rig.backend->task(), QString());
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Essay outline"});

        // A focus phase that is restarted is over as well: the one that
        // waits in its place has not begun, and is for no task.
        QTest::keyClick(w.window, Qt::Key_S);
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Essay outline"});
        QTest::keyClick(w.window, Qt::Key_Return);
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(5 * 60000);
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(w.rig.backend->task(), QString("Essay outline"));
        QTest::keyClick(w.window, Qt::Key_R);
        QCOMPARE(w.rig.backend->remaining(), 25 * 60);
        QCOMPARE(w.rig.backend->task(), QString());
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Problem set 2: 1"});
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aTaskPickedAfterTheCurrentOneWasMarkedDoneGetsTheSession()
    {
        // Two tasks, the second the current one, ten minutes into focus.
        Window w([](Rig &rig) {
            rig.backend->setTask("Lecture 3");
            rig.backend->setTask("Problem set 2");
            rig.backend->toggle();
            rig.pass(10 * 60000);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        // The task list has not been up yet. It loses a row all the same,
        // without a row it was still making getting in the way.
        QTest::failOnWarning(QRegularExpression("DelegateModel"));
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(w.rig.backend->task(), QString("Problem set 2"));

        // The task list no longer has the done task, so no row is marked as
        // the current one, and the cursor starts on the first.
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names(), QStringList{"Lecture 3"});
        QCOMPARE(w.names("current"), QStringList());
        QCOMPARE(w.names("cursor"), QStringList{"Lecture 3"});

        // Picking another task makes it the current one, as always, and the
        // session under way is added to it whole.
        QTest::keyClick(w.window, Qt::Key_Return);
        QCOMPARE(w.rig.backend->task(), QString("Lecture 3"));
        QVERIFY(w.rig.backend->running());
        w.rig.pass(15 * 60000);
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Lecture 3: 1"});
        // It is open, and so it stays the current task after the phase.
        QCOMPARE(w.rig.backend->task(), QString("Lecture 3"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void ctrlZTakesADoneMarkBack()
    {
        // Three tasks and nothing under way. The second one added is the
        // current task, which the task list has first.
        Window w([](Rig &rig) {
            for (const char *name : {"Lecture 3", "Problem set 2", "Read chapter 4", "Problem set 2"})
                rig.backend->setTask(name);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        const QStringList all{"Problem set 2", "Lecture 3", "Read chapter 4"};
        QTRY_COMPARE(w.names(), all);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Problem set 2"});
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Read chapter 4"}));
        QCOMPARE(w.rig.backend->task(), QString());

        // Ctrl+Z in the task list: the task is open again, back in the row
        // it had, and the current task again, and the bottom line says so.
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(w.names(), all);
        QCOMPARE(w.names("current"), QStringList{"Problem set 2"});
        QCOMPARE(w.status(), QString("Open again: Problem set 2"));
        QCOMPARE(openTasks(w.rig.dir), all);
        QCOMPARE(w.rig.backend->task(), QString("Problem set 2"));

        // Ctrl+Shift+Z marks it done once more, and Ctrl+Z takes that back.
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Read chapter 4"}));
        QCOMPARE(w.status(), QString("Done: Problem set 2"));
        QCOMPARE(w.rig.backend->task(), QString());
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(w.names(), all);
        QCOMPARE(w.rig.backend->task(), QString("Problem set 2"));

        // A task that was not the current one comes back as that. The cursor
        // is on one: the task that came under it when the current task left
        // the list, which it has stayed on since.
        QCOMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), (QStringList{"Problem set 2", "Read chapter 4"}));
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(w.names(), all);
        QCOMPARE(w.status(), QString("Open again: Lecture 3"));
        QCOMPARE(w.names("current"), QStringList{"Problem set 2"});

        // In the timer's view, five minutes into focus: the mark is taken
        // back from a task that the phase had kept as its own, so nothing
        // changes above the bottom line, which is where it is said.
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(5 * 60000);
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Read chapter 4"}));
        QCOMPARE(w.rig.backend->task(), QString("Problem set 2"));
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.status(), QString("Open again: Problem set 2"));
        QCOMPARE(openTasks(w.rig.dir), all);
        QCOMPARE(w.rig.backend->task(), QString("Problem set 2"));
        QCOMPARE(w.view(), QString("timer"));
        // It is open, so the session is its own and it stays the current
        // task when the phase is over.
        w.rig.pass(20 * 60000);
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Problem set 2: 1"});
        QCOMPARE(w.rig.backend->task(), QString("Problem set 2"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void ctrlZTakesBackTheTimersAndTheTaskListsActionsInTheirOrder()
    {
        // Two tasks, the first the current one.
        Window w([](Rig &rig) {
            for (const char *name : {"Lecture 3", "Problem set 2", "Lecture 3"})
                rig.backend->setTask(name);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        const auto undo = [&] { QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier); };
        const auto redo = [&] { QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier); };

        // Four actions, the timer's and the task list's in turn: a minute
        // more, the second task done, the focus phase skipped, the current
        // task done.
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Plus);
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_X);
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_S);
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(w.rig.backend->total(), 5 * 60);
        QCOMPARE(openTasks(w.rig.dir), QStringList());
        QCOMPARE(w.rig.backend->task(), QString());

        // Ctrl+Z takes them back one at a time, the last one first,
        // whichever view is up.
        undo();
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Lecture 3"});
        QCOMPARE(w.rig.backend->task(), QString("Lecture 3"));
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        undo();
        QCOMPARE(w.rig.backend->phase(), int(Backend::Focus));
        QCOMPARE(w.rig.backend->total(), 26 * 60);
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Lecture 3"});
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("tasks"));
        undo();
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Problem set 2"}));
        QCOMPARE(w.rig.backend->total(), 26 * 60);
        undo();
        QCOMPARE(w.rig.backend->total(), 25 * 60);
        // There is nothing before the first.
        undo();
        QCOMPARE(w.rig.backend->total(), 25 * 60);
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Problem set 2"}));
        QTRY_COMPARE(w.names("current"), QStringList{"Lecture 3"});

        // Ctrl+Shift+Z puts them back in the order they happened.
        redo();
        QCOMPARE(w.rig.backend->total(), 26 * 60);
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Problem set 2"}));
        redo();
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Lecture 3"});
        QCOMPARE(w.rig.backend->phase(), int(Backend::Focus));
        redo();
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        QCOMPARE(w.rig.backend->task(), QString("Lecture 3"));
        redo();
        QCOMPARE(openTasks(w.rig.dir), QStringList());
        QCOMPARE(w.rig.backend->task(), QString());
        redo();
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));

        // `pomo undo` and the card in the bar take back the same things.
        QVERIFY(w.control.handle("undo"));
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Lecture 3"});
        QVERIFY(w.control.handle("undo"));
        QCOMPARE(w.rig.backend->phase(), int(Backend::Focus));
        QVERIFY(w.control.handle("redo"));
        QVERIFY(w.control.handle("redo"));
        QCOMPARE(openTasks(w.rig.dir), QStringList());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aPhaseThatEndsForgetsTheTimersActionsAndKeepsTheTaskLists()
    {
        // Two tasks, the first the current one.
        Window w([](Rig &rig) {
            for (const char *name : {"Lecture 3", "Problem set 2", "Lecture 3"})
                rig.backend->setTask(name);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));

        // A minute more, and ten minutes into the phase the current task is
        // marked done. The phase keeps it, and runs out.
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Plus);
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(10 * 60000);
        QTest::keyClick(w.window, Qt::Key_X);
        w.rig.pass(16 * 60000);
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        QCOMPARE(w.rig.backend->completed(), 1);
        QCOMPARE(w.rig.backend->task(), QString());
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Problem set 2"});

        // The mark can still be taken back: the task is open again, and the
        // current task as it was. The session it got stays its own.
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.status(), QString("Open again: Lecture 3"));
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Problem set 2"}));
        QCOMPARE(w.rig.backend->task(), QString("Lecture 3"));
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Lecture 3: 1"});

        // The minute from before the phase ended is settled with it, and so
        // is the session: there is nothing more to take back.
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        QCOMPARE(w.rig.backend->completed(), 1);
        QCOMPARE(w.rig.backend->lengthMinutes(Backend::Focus), 26);
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Problem set 2"}));

        // What was taken back before a phase ended is kept the same way:
        // the mark can be put back after it, the skip of the break cannot.
        QTest::keyClick(w.window, Qt::Key_X);
        QTest::keyClick(w.window, Qt::Key_S);
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Problem set 2"}));
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(5 * 60000);
        QCOMPARE(w.rig.backend->phase(), int(Backend::Focus));
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Problem set 2"});
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(w.rig.backend->phase(), int(Backend::Focus));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aFocusPhaseThatIsBroughtBackIsForItsDoneTaskAgain()
    {
        // Three tasks, the first the current one, ten minutes into focus.
        Window w([](Rig &rig) {
            for (const char *name : {"Lecture 3", "Problem set 2", "Read chapter 4", "Lecture 3"})
                rig.backend->setTask(name);
            rig.backend->toggle();
            rig.pass(10 * 60000);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));

        // The task is marked done and kept by the phase, and then a slip of
        // the finger skips the phase, which lets the task go.
        QTest::keyClick(w.window, Qt::Key_X);
        QTest::keyClick(w.window, Qt::Key_S);
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        QCOMPARE(w.rig.backend->task(), QString());

        // Ctrl+Z brings the phase back, and with it what it was for: the
        // task is as done as it was, and the session is added to it.
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.rig.backend->phase(), int(Backend::Focus));
        QCOMPARE(w.rig.backend->remaining(), 15 * 60);
        QCOMPARE(w.rig.backend->task(), QString("Lecture 3"));
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Problem set 2", "Read chapter 4"}));
        w.rig.pass(15 * 60000);
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Lecture 3: 1"});
        QCOMPARE(w.rig.backend->task(), QString());

        // A restart taken back does the same.
        QTest::keyClick(w.window, Qt::Key_S);
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Problem set 2"});
        QTest::keyClick(w.window, Qt::Key_Return);
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(5 * 60000);
        QTest::keyClick(w.window, Qt::Key_X);
        QTest::keyClick(w.window, Qt::Key_R);
        QCOMPARE(w.rig.backend->task(), QString());
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.rig.backend->remaining(), 20 * 60);
        QCOMPARE(w.rig.backend->task(), QString("Problem set 2"));

        // Put back, the restart lets the task go again. A task picked after
        // that is the current one, and stays it when the phase comes back.
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(w.rig.backend->remaining(), 25 * 60);
        QCOMPARE(w.rig.backend->task(), QString());
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Read chapter 4"});
        QTest::keyClick(w.window, Qt::Key_Return);
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.rig.backend->remaining(), 20 * 60);
        QCOMPARE(w.rig.backend->task(), QString("Read chapter 4"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }
};

QTEST_MAIN(TaskListDoneTests)
#include "tasklist_done_tests.moc"
