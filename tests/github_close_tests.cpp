#include "rig.h"

// Telling GitHub: marking an issue done closes it there, Ctrl+Z opens it
// again, and what Pomo makes of the answers that come meanwhile.
class GitHubCloseTests : public PomoTest {
    Q_OBJECT

private slots:
    void xOnAnIssueClosesItOnGitHubAndMarksTheTaskDone()
    {
        // A local task, and two issues, the first of which has a finished
        // focus session and so comes first.
        Window w([](Rig &rig) {
            rig.backend->setTask("Lecture 3");
            rig.backend->setTask("");
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume"),
                                Gh::issue("beka/notes", 3, "Write up the meeting")});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Fix the crash on resume", "Write up the meeting"}));
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Return);
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(25 * 60000);
        QTest::keyClick(w.window, Qt::Key_N);
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names(), (QStringList{"Fix the crash on resume", "Lecture 3", "Write up the meeting"}));
        QTRY_COMPARE(w.names("cursor"), QStringList{"Fix the crash on resume"});

        // X on the issue: it is closed on GitHub, through gh and by its
        // address, and with that the task is done. It leaves the task list,
        // and the bottom line says what was done.
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Write up the meeting"}));
        QCOMPARE(w.status(), QString("Done: Fix the crash on resume"));
        QCOMPARE(w.gh.told(), QStringList{"issue close https://github.com/acme/app/issues/12"});
        QCOMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QCOMPARE(w.view(), QString("tasks"));
        // `pomo tasks` lists it no longer, and the stats still have what it
        // took.
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Write up the meeting"}));
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Fix the crash on resume: 1"});

        // A local task beside it is marked done as ever, and GitHub is told
        // nothing of it.
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), QStringList{"Write up the meeting"});
        QCOMPARE(w.status(), QString("Done: Lecture 3"));
        QCOMPARE(w.gh.told().size(), 1);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void closingAnIssueDoesNotHoldTheWindowUp()
    {
        // Two issues, and a gh that is slow from here on: told to close one,
        // it says nothing for as long as it is held.
        Window w([](Rig &rig) {
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume"),
                                Gh::issue("beka/notes", 3, "Write up the meeting")});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        const QStringList both{"Fix the crash on resume", "Write up the meeting"};
        QTRY_COMPARE(w.names(), both);
        writeFile(w.gh.held, "");

        // X: the bottom line says at once that GitHub is being told, and
        // until GitHub has answered the issue is the open task it was.
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(w.status(), QString("Closing on GitHub: Fix the crash on resume"));
        QTRY_COMPARE(w.gh.told(), QStringList{"issue close https://github.com/acme/app/issues/12"});
        QCOMPARE(w.names(), both);
        QCOMPARE(openTasks(w.rig.dir), both);
        QVERIFY(!w.rig.backend->canUndo());

        // The window does as it is told meanwhile: a task is added, and the
        // timer is started and paused.
        QTest::keyClick(w.window, Qt::Key_A);
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        w.type("Read chapter 4");
        QTest::keyClick(w.window, Qt::Key_Return);
        QTRY_COMPARE(w.names(), (QStringList{"Fix the crash on resume", "Write up the meeting", "Read chapter 4"}));
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Space);
        QVERIFY(w.rig.backend->running());
        w.rig.pass(60000);
        QTest::keyClick(w.window, Qt::Key_Space);
        QVERIFY(!w.rig.backend->running());

        // X on the issue once more is no reason to tell GitHub a second
        // time: the bottom line says again what is under way.
        QTest::keyClick(w.window, Qt::Key_T);
        QTRY_COMPARE(w.names("cursor"), QStringList{"Fix the crash on resume"});
        QTest::keyClick(w.window, Qt::Key_M);
        QCOMPARE(w.status(), QString("Alarm off"));
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(w.status(), QString("Closing on GitHub: Fix the crash on resume"));

        // The other issue is closed without waiting for the first.
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(w.status(), QString("Closing on GitHub: Write up the meeting"));
        QTRY_COMPARE(w.gh.told(), (QStringList{"issue close https://github.com/acme/app/issues/12",
                                               "issue close https://github.com/beka/notes/issues/3"}));
        QCOMPARE(w.names(), (QStringList{"Fix the crash on resume", "Write up the meeting", "Read chapter 4"}));

        // When GitHub answers, both are done, each closed once, and the
        // timer is as it was left.
        QVERIFY(QFile::remove(w.gh.held));
        QTRY_COMPARE(w.names(), QStringList{"Read chapter 4"});
        QVERIFY2(w.status().startsWith("Done: "), qPrintable(w.status()));
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Read chapter 4"});
        QCOMPARE(w.gh.told().size(), 2);
        QVERIFY(!w.rig.backend->running());
        QCOMPARE(w.rig.backend->remaining(), 24 * 60);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void anIssueThatCouldNotBeClosedStaysTheTaskItWas()
    {
        // gh is broken when it is told to close an issue, one way at a time.
        struct Way { const char *what; std::function<void(const Gh &)> breaks; };
        const QList<Way> ways{
            {"nobody is signed in to gh", [](const Gh &gh) { writeFile(gh.broken, "4"); }},
            {"gh fails, as it does with no network", [](const Gh &gh) { writeFile(gh.broken, "1"); }},
            {"gh is not there to run", [](const Gh &gh) { QFile::remove(gh.program); }},
        };
        for (const Way &way : ways) {
            // A local task and an issue, which is the current task.
            Window w([](Rig &rig) {
                rig.backend->setTask("Lecture 3");
                rig.backend->setTask("");
                switchGitHubOn(rig);
                Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume")});
            });
            QVERIFY2(w.window, way.what);
            QVERIFY(QTest::qWaitForWindowExposed(w.window));
            const QStringList both{"Fix the crash on resume", "Lecture 3"};
            QTRY_VERIFY2(w.names().size() == 2, way.what);
            QVERIFY(w.control.handle("task Fix the crash on resume"));
            QTRY_VERIFY2(w.names() == both, way.what);
            QTest::keyClick(w.window, Qt::Key_Up);
            QTRY_VERIFY2(w.names("cursor") == QStringList{"Fix the crash on resume"}, way.what);
            way.breaks(w.gh);

            // X: the bottom line says that the issue could not be closed,
            // and the task is as it was: open, in the task list, and the
            // current task. There is nothing for Ctrl+Z to take back.
            QTest::keyClick(w.window, Qt::Key_X);
            QTRY_VERIFY2(w.status() == "Couldn't close on GitHub: Fix the crash on resume", way.what);
            QVERIFY2(w.names() == both, way.what);
            QVERIFY2(w.names("current") == QStringList{"Fix the crash on resume"}, way.what);
            QVERIFY2(openTasks(w.rig.dir) == both, way.what);
            QVERIFY2(w.rig.backend->task() == "Fix the crash on resume", way.what);
            QVERIFY2(!w.rig.backend->canUndo(), way.what);
            QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
            QVERIFY2(openTasks(w.rig.dir) == both, way.what);
            // A gh that is there was told to close it, once.
            if (QFile::exists(w.gh.program))
                QVERIFY2(w.gh.told() == QStringList{"issue close https://github.com/acme/app/issues/12"}, way.what);

            // Mended, gh closes it at the next X, and nothing is left of
            // the failure.
            const Gh mended(w.rig.dir);
            QFile::remove(mended.broken);
            QTest::keyClick(w.window, Qt::Key_X);
            QTRY_VERIFY2(w.names() == QStringList{"Lecture 3"}, way.what);
            QVERIFY2(w.status() == "Done: Fix the crash on resume", way.what);
            QVERIFY2(w.rig.backend->task().isEmpty(), way.what);
            QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
        }
    }

    void xInTheTimersViewClosesTheCurrentIssueWhichItsFocusPhaseKeeps()
    {
        // Two issues. The first is the current task, and its focus phase has
        // run for ten minutes.
        Window w([](Rig &rig) {
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume"),
                                Gh::issue("beka/notes", 3, "Write up the meeting")});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), (QStringList{"Fix the crash on resume", "Write up the meeting"}));
        QTest::keyClick(w.window, Qt::Key_Return);
        QCOMPARE(w.view(), QString("timer"));
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(10 * 60000);
        QQuickItem *task = item(w.window->contentItem(), "task");
        QTRY_VERIFY(task->isVisible());

        // X in the timer's view: the issue is closed on GitHub and the task
        // done. It has left the task list, and as for any task marked done
        // in a focus phase, it is still what the session under way is for.
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.status(), QString("Done: Fix the crash on resume"));
        QCOMPARE(w.gh.told(), QStringList{"issue close https://github.com/acme/app/issues/12"});
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Write up the meeting"});
        QCOMPARE(w.rig.backend->task(), QString("Fix the crash on resume"));
        QVERIFY(task->isVisible());
        QCOMPARE(task->property("text").toString(), QString("Fix the crash on resume"));
        QCOMPARE(w.view(), QString("timer"));
        QVERIFY(w.rig.backend->running());
        // A closed issue is not among those GitHub gives from here on.
        w.gh.assign({Gh::issue("beka/notes", 3, "Write up the meeting")});

        // The phase runs out: the session is added to the issue, and after
        // that there is no current task.
        w.rig.pass(15 * 60000);
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Fix the crash on resume: 1"});
        QCOMPARE(w.rig.backend->task(), QString());
        QVERIFY(!task->isVisible());

        // With no focus phase under way, an issue marked done is the current
        // task no longer, from the moment it is closed.
        QTest::keyClick(w.window, Qt::Key_S);
        QTest::keyClick(w.window, Qt::Key_T);
        QVERIFY(w.answered());
        QTRY_COMPARE(w.names(), QStringList{"Write up the meeting"});
        QTest::keyClick(w.window, Qt::Key_Return);
        QCOMPARE(w.rig.backend->task(), QString("Write up the meeting"));
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.status(), QString("Done: Write up the meeting"));
        QCOMPARE(w.rig.backend->task(), QString());
        QVERIFY(!task->isVisible());
        QCOMPARE(openTasks(w.rig.dir), QStringList());
        QCOMPARE(w.gh.told(), (QStringList{"issue close https://github.com/acme/app/issues/12",
                                           "issue close https://github.com/beka/notes/issues/3"}));
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Fix the crash on resume: 1"});
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void ctrlZOpensAnIssueAgainOnGitHubAndPutsTheTaskBack()
    {
        // A local task, and an issue that is the current task.
        Window w([](Rig &rig) {
            rig.backend->setTask("Lecture 3");
            rig.backend->setTask("");
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume")});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        const QStringList both{"Fix the crash on resume", "Lecture 3"};
        const QString close = "issue close https://github.com/acme/app/issues/12";
        const QString reopen = "issue reopen https://github.com/acme/app/issues/12";
        QTRY_COMPARE(w.names().size(), 2);
        QVERIFY(w.control.handle("task Fix the crash on resume"));
        QTRY_COMPARE(w.names(), both);
        QTest::keyClick(w.window, Qt::Key_Up);
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), QStringList{"Lecture 3"});
        QCOMPARE(w.rig.backend->task(), QString());

        // Ctrl+Z: the issue is opened again on GitHub, and with that the
        // task is open again: back in the task list, in the row it had, and
        // the current task again. The bottom line says so.
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(w.names(), both);
        QCOMPARE(w.status(), QString("Open again: Fix the crash on resume"));
        QCOMPARE(w.gh.told(), (QStringList{close, reopen}));
        QCOMPARE(w.names("current"), QStringList{"Fix the crash on resume"});
        QCOMPARE(openTasks(w.rig.dir), both);
        QCOMPARE(w.rig.backend->task(), QString("Fix the crash on resume"));

        // Ctrl+Shift+Z closes it once more, and Ctrl+Z opens it again.
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_COMPARE(w.names(), QStringList{"Lecture 3"});
        QCOMPARE(w.status(), QString("Done: Fix the crash on resume"));
        QCOMPARE(w.gh.told(), (QStringList{close, reopen, close}));
        QCOMPARE(w.rig.backend->task(), QString());
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(w.names(), both);
        QCOMPARE(w.gh.told(), (QStringList{close, reopen, close, reopen}));
        QCOMPARE(w.rig.backend->task(), QString("Fix the crash on resume"));

        // A local task's mark is taken back as ever, and GitHub is told
        // nothing of it.
        QCOMPARE(w.names("cursor"), QStringList{"Lecture 3"});
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), QStringList{"Fix the crash on resume"});
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(w.names(), both);
        QCOMPARE(w.status(), QString("Open again: Lecture 3"));
        QCOMPARE(w.gh.told().size(), 4);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void anIssueThatCouldNotBeOpenedAgainStaysDone()
    {
        // A local task, and an issue that was the current task when it was
        // marked done.
        Window w([](Rig &rig) {
            rig.backend->setTask("Lecture 3");
            rig.backend->setTask("");
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume")});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        const QStringList both{"Fix the crash on resume", "Lecture 3"};
        const QString close = "issue close https://github.com/acme/app/issues/12";
        const QString reopen = "issue reopen https://github.com/acme/app/issues/12";
        QTRY_COMPARE(w.names().size(), 2);
        QVERIFY(w.control.handle("task Fix the crash on resume"));
        QTRY_COMPARE(w.names(), both);
        QTest::keyClick(w.window, Qt::Key_Up);
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), QStringList{"Lecture 3"});

        // gh fails when Ctrl+Z is pressed: the bottom line says that the
        // issue could not be opened again, and the task is as it was, done.
        writeFile(w.gh.broken, "1");
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(w.status(), QString("Couldn't reopen on GitHub: Fix the crash on resume"));
        QCOMPARE(w.gh.told(), (QStringList{close, reopen}));
        QCOMPARE(w.names(), QStringList{"Lecture 3"});
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Lecture 3"});
        QCOMPARE(w.rig.backend->task(), QString());

        // The mark is still there to take back. With gh mended, Ctrl+Z opens
        // the issue again, and the task is back as the current one.
        QVERIFY(QFile::remove(w.gh.broken));
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(w.names(), both);
        QCOMPARE(w.status(), QString("Open again: Fix the crash on resume"));
        QCOMPARE(w.gh.told(), (QStringList{close, reopen, reopen}));
        QCOMPARE(w.rig.backend->task(), QString("Fix the crash on resume"));

        // Nor is the mark put back by a Ctrl+Shift+Z at which gh fails: the
        // issue stays open, and the mark is there to put back once gh is
        // mended.
        writeFile(w.gh.broken, "4");
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_COMPARE(w.status(), QString("Couldn't close on GitHub: Fix the crash on resume"));
        QCOMPARE(w.names(), both);
        QCOMPARE(openTasks(w.rig.dir), both);
        QCOMPARE(w.rig.backend->task(), QString("Fix the crash on resume"));
        QVERIFY(QFile::remove(w.gh.broken));
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_COMPARE(w.names(), QStringList{"Lecture 3"});
        QCOMPARE(w.status(), QString("Done: Fix the crash on resume"));
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(w.names(), both);
        QCOMPARE(w.gh.told(), (QStringList{close, reopen, reopen, close, close, reopen}));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void onlyAnIssuesOwnMarkWaitsForGitHubToBeTakenBack()
    {
        // A local task that was just marked done, and an issue. From here on
        // gh is slow.
        Window w([](Rig &rig) {
            rig.backend->setTask("Lecture 3");
            rig.backend->setTask("");
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume")});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        const QString close = "issue close https://github.com/acme/app/issues/12";
        const QString reopen = "issue reopen https://github.com/acme/app/issues/12";
        const QStringList both{"Lecture 3", "Fix the crash on resume"};
        QTRY_COMPARE(w.names(), both);
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), QStringList{"Fix the crash on resume"});
        writeFile(w.gh.held, "");

        // X on the issue, and before GitHub has answered a phase is skipped.
        // The timer is not held up by GitHub: Ctrl+Z takes the skip back
        // there and then, and Ctrl+Shift+Z skips again.
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.gh.told(), QStringList{close});
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_S);
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.rig.backend->phase(), int(Backend::Focus));
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.rig.backend->phase(), int(Backend::Focus));

        // Nor is a local task: the next Ctrl+Z takes its mark back, and
        // Ctrl+Shift+Z puts it back, while the issue is still being closed.
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.status(), QString("Open again: Lecture 3"));
        QTRY_COMPARE(w.names(), both);
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(w.status(), QString("Done: Lecture 3"));
        QTRY_COMPARE(w.names(), QStringList{"Fix the crash on resume"});
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Fix the crash on resume"});
        QCOMPARE(w.gh.told(), QStringList{close});

        // Once the issue is closed, its mark is the latest thing done, and
        // Ctrl+Z is for it: GitHub is told to open it again.
        QVERIFY(QFile::remove(w.gh.held));
        QTRY_COMPARE(w.names(), QStringList());
        QCOMPARE(w.status(), QString("Done: Fix the crash on resume"));
        writeFile(w.gh.held, "");
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.status(), QString("Reopening on GitHub: Fix the crash on resume"));
        QTRY_COMPARE(w.gh.told(), (QStringList{close, reopen}));

        // That mark is GitHub's to take back, and until GitHub has answered
        // Ctrl+Z goes no further: GitHub is not told a second time, the
        // bottom line says what is under way, and the local task, whose
        // mark comes before the issue's, stays done.
        QTest::keyClick(w.window, Qt::Key_M);
        QCOMPARE(w.status(), QString("Alarm off"));
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.status(), QString("Reopening on GitHub: Fix the crash on resume"));
        QCOMPARE(openTasks(w.rig.dir), QStringList());

        // The timer goes on being its user's meanwhile.
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_S);
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.rig.backend->phase(), int(Backend::Focus));
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.gh.told(), (QStringList{close, reopen}));

        // Opened again, the issue is back, and the next Ctrl+Z is for the
        // local task: nothing was lost, and the order is the one things
        // were done in.
        QVERIFY(QFile::remove(w.gh.held));
        QTRY_COMPARE(w.names(), QStringList{"Fix the crash on resume"});
        QCOMPARE(w.status(), QString("Open again: Fix the crash on resume"));
        QCOMPARE(w.gh.told(), (QStringList{close, reopen}));
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(w.names(), both);
        QCOMPARE(w.status(), QString("Open again: Lecture 3"));
        QCOMPARE(w.gh.told(), (QStringList{close, reopen}));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void withTheGitHubSourceOffAnIssueIsNotPomosToMarkDone()
    {
        // An issue that the task list has from a time the source was on. It
        // is the current task, five minutes into focus, and pomo.conf says
        // nothing of GitHub now: the issue is set aside, in no row of the
        // task list, and the current task still, which its focus phase
        // keeps.
        Window w([](Rig &rig) {
            rig.backend->takeIssues({{"acme/app", 12, "Fix the crash on resume", "https://github.com/acme/app/issues/12"}});
            rig.backend->setTask("Fix the crash on resume");
            rig.backend->toggle();
            rig.pass(5 * 60000);
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QCOMPARE(w.view(), QString("timer"));
        QCOMPARE(w.rig.backend->task(), QString("Fix the crash on resume"));
        QCOMPARE(openTasks(w.rig.dir), QStringList());

        // X leaves it as it is, and the bottom line says where issues are
        // changed. So does `pomo task --done`, which is told that the task
        // was not marked.
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(w.status(), QString("Issues are changed on GitHub"));
        QTest::keyClick(w.window, Qt::Key_M);
        QStringList answers;
        QVERIFY(w.control.handle("task --done", [&](bool done) { answers << (done ? "done" : "not done"); }));
        QCOMPARE(answers, QStringList{"not done"});
        QCOMPARE(w.status(), QString("Issues are changed on GitHub"));
        QCOMPARE(w.rig.backend->task(), QString("Fix the crash on resume"));
        QVERIFY(!w.rig.backend->canUndo());

        // The session is the issue's all the same, and gh was not once run:
        // a Pomo that was not asked to go to GitHub tells it nothing.
        w.rig.pass(20 * 60000);
        QCOMPARE(sessionsByTask(w.rig), QStringList{"Fix the crash on resume: 1"});
        QCOMPARE(w.gh.said(), QStringList());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void whatIsSaidOfTellingGitHubIsInTheLanguage()
    {
        Window w([](Rig &rig) {
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume")});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), QStringList{"Fix the crash on resume"});
        write(w.rig.dir.filePath("language"), "de\n");
        QTRY_COMPARE(w.translator.language(), QString("de"));

        // Closing, and failing to: both are said in German. gh is held so
        // that the first can be read before the second takes its place.
        writeFile(w.gh.broken, "1");
        writeFile(w.gh.held, "");
        QTest::keyClick(w.window, Qt::Key_X);
        QCOMPARE(w.status(), QString("Wird auf GitHub geschlossen: Fix the crash on resume"));
        QVERIFY(QFile::remove(w.gh.held));
        QTRY_COMPARE(w.status(), QString("Auf GitHub nicht geschlossen: Fix the crash on resume"));
        QVERIFY(QFile::remove(w.gh.broken));
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.status(), QString("Erledigt: Fix the crash on resume"));

        // And so are opening again, and failing to.
        writeFile(w.gh.broken, "1");
        writeFile(w.gh.held, "");
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.status(), QString("Wird auf GitHub wieder geöffnet: Fix the crash on resume"));
        QVERIFY(QFile::remove(w.gh.held));
        QTRY_COMPARE(w.status(), QString("Auf GitHub nicht wieder geöffnet: Fix the crash on resume"));
        QVERIFY(QFile::remove(w.gh.broken));
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(w.status(), QString("Wieder offen: Fix the crash on resume"));
        QCOMPARE(w.names(), QStringList{"Fix the crash on resume"});
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void pomoTaskDoneClosesTheCurrentIssueAndAnswersWhenGitHubHas()
    {
        // A local task, and an issue that is the current task. From here on
        // gh is slow.
        Window w([](Rig &rig) {
            rig.backend->setTask("Lecture 3");
            rig.backend->setTask("");
            switchGitHubOn(rig);
            Gh(rig.dir).assign({Gh::issue("acme/app", 12, "Fix the crash on resume")});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        const QStringList both{"Fix the crash on resume", "Lecture 3"};
        const QString close = "issue close https://github.com/acme/app/issues/12";
        const QString reopen = "issue reopen https://github.com/acme/app/issues/12";
        QTRY_COMPARE(w.names().size(), 2);
        QVERIFY(w.control.handle("task Fix the crash on resume"));
        QTRY_COMPARE(w.names(), both);
        writeFile(w.gh.held, "");
        // A command from a terminal waits for its answer, so the Pomo it is
        // sent to needs the event loop running meanwhile.
        const QString run = w.rig.dir.filePath("run");
        const auto sent = [&](const QString &command) {
            return QtConcurrent::run([=] { return Control::ask(command, run); });
        };

        // `pomo task --done`: GitHub is told to close the issue, and the
        // command is not answered before GitHub has answered.
        QFuture<Control::Answer> asked = sent("task --done");
        QTRY_COMPARE(w.gh.told(), QStringList{close});
        QVERIFY(!asked.isFinished());
        QCOMPARE(openTasks(w.rig.dir), both);
        QVERIFY(QFile::remove(w.gh.held));
        QTRY_VERIFY(asked.isFinished());
        QCOMPARE(asked.result(), Control::Done);
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Lecture 3"});
        QCOMPARE(w.rig.backend->task(), QString());
        QCOMPARE(w.status(), QString("Done: Fix the crash on resume"));

        // `pomo undo` is answered at once, like any command to the timer,
        // and the issue is opened again behind it.
        asked = sent("undo");
        QTRY_VERIFY(asked.isFinished());
        QCOMPARE(asked.result(), Control::Done);
        QTRY_COMPARE(w.names(), both);
        QCOMPARE(w.gh.told(), (QStringList{close, reopen}));
        QCOMPARE(w.rig.backend->task(), QString("Fix the crash on resume"));

        // With a gh that fails, the answer is that it failed, and the issue
        // is still the open task and the current task it was.
        writeFile(w.gh.broken, "1");
        asked = sent("task --done");
        QTRY_VERIFY(asked.isFinished());
        QCOMPARE(asked.result(), Control::Failed);
        QCOMPARE(w.gh.told(), (QStringList{close, reopen, close}));
        QCOMPARE(openTasks(w.rig.dir), both);
        QCOMPARE(w.rig.backend->task(), QString("Fix the crash on resume"));
        QCOMPARE(w.status(), QString("Couldn't close on GitHub: Fix the crash on resume"));
        QVERIFY(QFile::remove(w.gh.broken));

        // A local task is marked done there and then, as ever, and GitHub
        // is told nothing of it.
        QVERIFY(w.control.handle("task Lecture 3"));
        asked = sent("task --done");
        QTRY_VERIFY(asked.isFinished());
        QCOMPARE(asked.result(), Control::Done);
        QCOMPARE(openTasks(w.rig.dir), QStringList{"Fix the crash on resume"});
        QCOMPARE(w.gh.told().size(), 3);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void whatGitHubAnswersAfterACloseNeitherBringsTheIssueBackNorTakesItAwayAgain()
    {
        // Two issues, the first of which is marked done, and so closed.
        const QJsonObject crash = Gh::issue("acme/app", 12, "Fix the crash on resume");
        const QJsonObject meeting = Gh::issue("beka/notes", 3, "Write up the meeting");
        Window w([&](Rig &rig) {
            switchGitHubOn(rig);
            Gh(rig.dir).assign({crash, meeting});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.names(), (QStringList{"Fix the crash on resume", "Write up the meeting"}));
        QVERIFY(w.answered());
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), QStringList{"Write up the meeting"});
        QSignalSpy said(w.rig.backend.get(), &Backend::announced);
        // The task list shown again asks GitHub; what it holds once GitHub
        // has answered.
        const auto askedAgain = [&] {
            QTest::keyClick(w.window, Qt::Key_T);
            QTest::keyClick(w.window, Qt::Key_T);
            return w.answered() ? w.names() : QStringList{"GitHub has not answered"};
        };

        // GitHub's search can go on naming an issue for a while after it
        // was closed. The answer still has the issue, beside one that is
        // new: the task marked done is not back.
        const QJsonObject settings = Gh::issue("acme/app", 13, "Tidy the settings");
        const QJsonObject docs = Gh::issue("acme/app", 14, "Write the docs");
        w.gh.assign({crash, meeting, settings});
        QCOMPARE(askedAgain(), (QStringList{"Write up the meeting", "Tidy the settings"}));
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Write up the meeting", "Tidy the settings"}));

        // Then GitHub's answer has the closed issue no longer. Nothing is
        // left for that to take away: the task is done as it was, and no
        // word is said of it.
        w.gh.assign({meeting, settings, docs});
        const QStringList three{"Write up the meeting", "Tidy the settings", "Write the docs"};
        QCOMPARE(askedAgain(), three);
        QCOMPARE(said.count(), 0);

        // And when GitHub names it once more, so soon after the mark, it is
        // not back either: of an issue that was just marked done here, the
        // search is taken to be running behind. One that left by itself is
        // open again the moment GitHub gives it again.
        w.gh.assign({crash, meeting, settings, docs});
        QCOMPARE(askedAgain(), three);
        QCOMPARE(openTasks(w.rig.dir), three);
        QCOMPARE(said.count(), 0);

        // Ctrl+Z still takes the mark back, by opening the issue again, and
        // the one mark is all there is to take back.
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(w.names(), (QStringList{"Fix the crash on resume", "Write up the meeting", "Tidy the settings", "Write the docs"}));
        QCOMPARE(w.status(), QString("Open again: Fix the crash on resume"));
        QCOMPARE(w.gh.told(), (QStringList{"issue close https://github.com/acme/app/issues/12",
                                           "issue reopen https://github.com/acme/app/issues/12"}));
        QVERIFY(!w.rig.backend->canUndo());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void anIssueMarkedDoneHereAndOpenedAgainOnGitHubIsAnOpenTaskAgain()
    {
        // A local task and two issues. The first issue has a finished focus
        // session, and nothing is the current task.
        const QJsonObject crash = Gh::issue("acme/app", 12, "Fix the crash on resume");
        const QJsonObject meeting = Gh::issue("beka/notes", 3, "Write up the meeting");
        const QString close = "issue close https://github.com/acme/app/issues/12";
        auto first = std::make_unique<Window>([&](Rig &rig) {
            rig.backend->setTask("Lecture 3");
            rig.backend->setTask("");
            switchGitHubOn(rig);
            Gh(rig.dir).assign({crash, meeting});
        });
        {
            Window &w = *first;
            QVERIFY(w.window);
            QVERIFY(QTest::qWaitForWindowExposed(w.window));
            QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Fix the crash on resume", "Write up the meeting"}));
            QTest::keyClick(w.window, Qt::Key_Down);
            QTest::keyClick(w.window, Qt::Key_Return);
            QTest::keyClick(w.window, Qt::Key_Space);
            w.rig.pass(25 * 60000);
            QTest::keyClick(w.window, Qt::Key_Space);
            w.rig.pass(5 * 60000);
            QTest::keyClick(w.window, Qt::Key_N);
            QTest::keyClick(w.window, Qt::Key_T);
            const QStringList all{"Fix the crash on resume", "Lecture 3", "Write up the meeting"};
            QTRY_COMPARE(w.names(), all);
            QVERIFY(w.answered());

            // The local task is marked done, and then the issue, which
            // closes it on GitHub.
            QTest::keyClick(w.window, Qt::Key_Down);
            QTest::keyClick(w.window, Qt::Key_X);
            QTRY_COMPARE(w.names(), (QStringList{"Fix the crash on resume", "Write up the meeting"}));
            QTest::keyClick(w.window, Qt::Key_Up);
            QTest::keyClick(w.window, Qt::Key_X);
            QTRY_COMPARE(w.names(), QStringList{"Write up the meeting"});
            QCOMPARE(w.gh.told(), QStringList{close});
            QSignalSpy said(w.rig.backend.get(), &Backend::announced);
            const auto refreshed = [&] {
                QTest::keyClick(w.window, Qt::Key_F5);
                return w.answered() ? w.names() : QStringList{"GitHub has not answered"};
            };

            // A minute later GitHub's answer still names the issue: that is
            // its search running behind, and the task stays done.
            w.rig.pass(60000);
            QCOMPARE(refreshed(), QStringList{"Write up the meeting"});

            // Six minutes after the mark the search has long caught up. An
            // answer that names the issue now names an open issue: someone
            // opened it again on GitHub. It is a task again, the one it was,
            // with the session it had, and nothing is said of it.
            w.rig.pass(5 * 60000);
            QCOMPARE(refreshed(), (QStringList{"Fix the crash on resume", "Write up the meeting"}));
            QCOMPARE(w.marks(), (QStringList{"acme/app#12", "beka/notes#3"}));
            QCOMPARE(w.taken(), (QStringList{"1 session · 25 min", ""}));
            QCOMPARE(openTasks(w.rig.dir), (QStringList{"Fix the crash on resume", "Write up the meeting"}));
            QCOMPARE(sessionsByTask(w.rig), QStringList{"Fix the crash on resume: 1"});
            QCOMPARE(said.count(), 0);

            // Its done mark is no longer there for Ctrl+Z to take back, and
            // GitHub is not told to open an issue that is open: Ctrl+Z is
            // for what was done before it, the local task's mark, and after
            // that there is nothing left to take back.
            QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
            QCOMPARE(w.status(), QString("Open again: Lecture 3"));
            QTRY_COMPARE(w.names(), all);
            QVERIFY(!w.rig.backend->canUndo());
            QCOMPARE(w.gh.told(), QStringList{close});

            // It is marked done once more, and Pomo is closed.
            QTest::keyClick(w.window, Qt::Key_Up);
            QTest::keyClick(w.window, Qt::Key_Up);
            QTRY_COMPARE(w.names("cursor"), QStringList{"Fix the crash on resume"});
            QTest::keyClick(w.window, Qt::Key_X);
            QTRY_COMPARE(w.names(), (QStringList{"Lecture 3", "Write up the meeting"}));
            QCOMPARE(w.gh.told(), (QStringList{close, close}));
            QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
        }

        // The Pomo that is opened after it goes by the time of the mark as
        // well. Opened at once, it is answered by a search that is still
        // behind, and the issue stays done.
        Window w([&](Rig &rig) { Gh(rig.dir).assign({crash, meeting}); }, &first->rig);
        first.reset();
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QCOMPARE(w.view(), QString("tasks"));
        QVERIFY(w.answered());
        QCOMPARE(w.gh.said().size(), 1);
        QCOMPARE(w.names(), (QStringList{"Lecture 3", "Write up the meeting"}));

        // Six minutes later the answer is taken at its word: the issue is
        // open on GitHub, and an open task again, with what it took.
        w.rig.pass(6 * 60000);
        QTest::keyClick(w.window, Qt::Key_F5);
        QVERIFY(w.answered());
        QCOMPARE(w.names(), (QStringList{"Fix the crash on resume", "Lecture 3", "Write up the meeting"}));
        QCOMPARE(w.taken(), (QStringList{"1 session · 25 min", "", ""}));
        QCOMPARE(w.gh.told(), QStringList());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void anIssueWithoutAnAddressIsNamedToNoGh()
    {
        // gh closes the issue at the address it is given, and takes anything
        // that is no address for a number in the repository of the folder it
        // runs in. An issue that came without its address is so not closed:
        // gh is told nothing, and the task stays as it was.
        for (const QString &url : {QString(), QString("12"), QString("#12"), QString("acme/app#12"),
                                   QString("--repo=acme/app"), QString("github.com/acme/app/issues/12")}) {
            QJsonObject issue = Gh::issue("acme/app", 12, "Fix the crash on resume");
            issue.insert("url", url);
            Window w([&](Rig &rig) {
                switchGitHubOn(rig);
                Gh(rig.dir).assign({issue});
            });
            QVERIFY2(w.window, qPrintable(url));
            QVERIFY(QTest::qWaitForWindowExposed(w.window));
            QTRY_VERIFY2(w.names() == QStringList{"Fix the crash on resume"}, qPrintable(url));

            QTest::keyClick(w.window, Qt::Key_X);
            QTRY_VERIFY2(w.status() == "Couldn't close on GitHub: Fix the crash on resume", qPrintable(url));
            QVERIFY2(w.gh.told().isEmpty(), qPrintable(url + ": " + w.gh.told().join(", ")));
            QVERIFY2(openTasks(w.rig.dir) == QStringList{"Fix the crash on resume"}, qPrintable(url));
            QVERIFY2(!w.rig.backend->canUndo(), qPrintable(url));
            QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
        }
    }

    void anAnswerThatWasOnItsWayWhileAnIssueWasOpenedAgainDoesNotTakeItAway()
    {
        // Two issues. The first is the current task, and is marked done, and
        // so closed: what GitHub answers from here on has it no longer.
        const QJsonObject crash = Gh::issue("acme/app", 12, "Fix the crash on resume");
        const QJsonObject meeting = Gh::issue("beka/notes", 3, "Write up the meeting");
        Window w([&](Rig &rig) {
            switchGitHubOn(rig);
            Gh(rig.dir).assign({crash, meeting});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        const QStringList both{"Fix the crash on resume", "Write up the meeting"};
        QTRY_COMPARE(w.names(), both);
        QVERIFY(w.answered());
        QVERIFY(w.control.handle("task Fix the crash on resume"));
        QTRY_COMPARE(w.names("current"), QStringList{"Fix the crash on resume"});
        QCOMPARE(w.names("cursor"), QStringList{"Fix the crash on resume"});
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.names(), QStringList{"Write up the meeting"});
        w.gh.assign({meeting});

        // The task list is shown again, which asks GitHub, and GitHub is
        // slow to answer. Meanwhile Ctrl+Z has the issue opened again, which
        // GitHub does at once: the task is back, and the current task again.
        writeFile(w.gh.searchHeld, "");
        const int calls = w.gh.said().size();
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_T);
        QVERIFY(w.github->refreshing());
        QTRY_COMPARE(w.gh.said().size(), calls + 1);
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(w.names(), both);
        QCOMPARE(w.rig.backend->task(), QString("Fix the crash on resume"));
        QVERIFY(w.github->refreshing());
        QSignalSpy said(w.rig.backend.get(), &Backend::announced);

        // The answer that was on its way comes now. It was asked for while
        // the issue was closed, and has it not, which takes the issue away
        // from nobody: of an issue GitHub was told of meanwhile, that answer
        // knows nothing.
        QVERIFY(QFile::remove(w.gh.searchHeld));
        QVERIFY(w.answered());
        QCOMPARE(w.names(), both);
        QCOMPARE(w.names("current"), QStringList{"Fix the crash on resume"});
        QCOMPARE(w.rig.backend->task(), QString("Fix the crash on resume"));
        QCOMPARE(openTasks(w.rig.dir), both);
        QCOMPARE(said.count(), 0);

        // GitHub's search can be as slow to name an issue that was opened
        // again as to drop one that was closed. An answer asked for a minute
        // later that still lacks the issue is that search, running behind,
        // and takes the issue away from nobody either.
        const auto askedAgain = [&] {
            QTest::keyClick(w.window, Qt::Key_T);
            QTest::keyClick(w.window, Qt::Key_T);
            return w.answered() ? w.names() : QStringList{"GitHub has not answered"};
        };
        w.rig.pass(60000);
        QCOMPARE(askedAgain(), both);
        QCOMPARE(w.rig.backend->task(), QString("Fix the crash on resume"));
        QCOMPARE(said.count(), 0);

        // Six minutes after it was opened again, an answer is taken at its
        // word. With the issue in it, the issue stays; without it, closed
        // on GitHub by someone else this time, the issue leaves the task
        // list as any does.
        w.rig.pass(5 * 60000);
        w.gh.assign({crash, meeting});
        QCOMPARE(askedAgain(), both);
        w.gh.assign({meeting});
        QCOMPARE(askedAgain(), QStringList{"Write up the meeting"});
        QCOMPARE(w.rig.backend->task(), QString());
        const QStringList told{"issue close https://github.com/acme/app/issues/12",
                               "issue reopen https://github.com/acme/app/issues/12"};
        QCOMPARE(w.gh.told(), told);

        // Its mark is no longer there for Ctrl+Shift+Z to put back: GitHub
        // is not told to close an issue that left the task list by itself.
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QVERIFY(!w.rig.backend->canRedo());
        QCOMPARE(said.count(), 0);
        QCOMPARE(w.gh.told(), told);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void anAnswerThatComesWhileAnIssueIsBeingClosedLeavesItToBeMarkedDone()
    {
        // Two issues. X on the first: GitHub is told to close it, and gh is
        // slow to say that it has.
        const QJsonObject crash = Gh::issue("acme/app", 12, "Fix the crash on resume");
        const QJsonObject meeting = Gh::issue("beka/notes", 3, "Write up the meeting");
        Window w([&](Rig &rig) {
            switchGitHubOn(rig);
            Gh(rig.dir).assign({crash, meeting});
        });
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        const QStringList both{"Fix the crash on resume", "Write up the meeting"};
        const QString close = "issue close https://github.com/acme/app/issues/12";
        const QString reopen = "issue reopen https://github.com/acme/app/issues/12";
        QTRY_COMPARE(w.names(), both);
        QVERIFY(w.answered());
        writeFile(w.gh.tellingHeld, "");
        QTest::keyClick(w.window, Qt::Key_X);
        QTRY_COMPARE(w.gh.told(), QStringList{close});
        QCOMPARE(w.status(), QString("Closing on GitHub: Fix the crash on resume"));

        // GitHub has closed it by then, and what it answers to F5 has the
        // issue no longer. That is not for the answer to act on: the issue
        // is being marked done, and is in the task list until it is.
        w.gh.assign({meeting});
        QTest::keyClick(w.window, Qt::Key_F5);
        QVERIFY(w.github->refreshing());
        QVERIFY(w.answered());
        QCOMPARE(w.names(), both);
        QCOMPARE(openTasks(w.rig.dir), both);

        // gh says that the issue is closed: the task is done by its user's
        // mark, said as ever, and the mark is there to take back.
        QVERIFY(QFile::remove(w.gh.tellingHeld));
        QTRY_COMPARE(w.names(), QStringList{"Write up the meeting"});
        QCOMPARE(w.status(), QString("Done: Fix the crash on resume"));
        QVERIFY(w.rig.backend->canUndo());
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(w.names(), both);
        QCOMPARE(w.gh.told(), (QStringList{close, reopen}));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }
};

QTEST_MAIN(GitHubCloseTests)
#include "github_close_tests.moc"
