#include "rig.h"

// The window itself: the timer's view, the keys, the bottom line and the
// shortcuts overlay.
class WindowTests : public PomoTest {
    Q_OBJECT

private slots:
    void theWindowSaysWhenNotificationsAreSilenced()
    {
        Window w;
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QCOMPARE(w.status(), QString("Press ? for shortcuts"));

        // From the task list a new Pomo opens on, to the timer.
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Space);
        QTRY_COMPARE(w.status(), QString("Notifications silenced"));
        QTest::keyClick(w.window, Qt::Key_Space);
        QTRY_COMPARE(w.status(), QString("Press ? for shortcuts"));

        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theBarIsToldWhenTheTimerChanges()
    {
        Window w;
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        // Told through the shell as Pomo opens, once for all it set up, and
        // not again while nothing changes.
        const auto told = [&w] { return w.shell.said().count("pomo.timer refresh"); };
        QTRY_COMPARE(told(), 1);
        QTest::qWait(200);
        QCOMPARE(told(), 1);

        // Focus starts, and the bar is told: what it reads then is the timer
        // that runs.
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Space);
        QTRY_VERIFY(told() > 1);
        QVERIFY(readFile(w.control.statePath()).contains("\"running\":true"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theWindowDrivesTheTimerFromTheKeyboard()
    {
        Window w;
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));

        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("timer"));
        QTest::keyClick(w.window, Qt::Key_Space);
        QVERIFY(w.rig.backend->running());
        QTest::keyClick(w.window, Qt::Key_Plus);
        QCOMPARE(w.rig.backend->total(), 26 * 60);
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.rig.backend->total(), 25 * 60);
        QTest::keyClick(w.window, Qt::Key_S);
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        QTest::keyClick(w.window, Qt::Key_R);
        QVERIFY(!w.rig.backend->running());

        // Focus was running a moment ago, so the shell may still be lifting.
        QTRY_COMPARE(w.status(), QString("Press ? for shortcuts"));
        QTest::keyClick(w.window, Qt::Key_M);
        QVERIFY(!w.alarm.enabled());
        QCOMPARE(w.status(), QString("Alarm off"));
        QTest::keyClick(w.window, Qt::Key_M);
        QVERIFY(w.alarm.enabled());
        QCOMPARE(w.status(), QString("Alarm on"));

        QTest::keyClick(w.window, Qt::Key_D);
        QVERIFY(!w.quiet.enabled());
        QCOMPARE(w.status(), QString("Focus leaves notifications on"));
        QTest::keyClick(w.window, Qt::Key_D);
        QVERIFY(w.quiet.enabled());
        QCOMPARE(w.status(), QString("Focus silences notifications"));

        QTest::keyClick(w.window, Qt::Key_Question);
        QVERIFY(w.window->property("helpVisible").toBool());
        QTest::keyClick(w.window, Qt::Key_Escape);
        QVERIFY(!w.window->property("helpVisible").toBool());

        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void pomoAlarmOffAndQuietOffReachTheWindow()
    {
        Window w;
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        // Focus runs, and keeps notifications silenced meanwhile.
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Space);
        QTRY_COMPARE(w.status(), QString("Notifications silenced"));

        // `pomo alarm off` is the window's M, from outside.
        QVERIFY(w.control.handle("alarm off"));
        QVERIFY(!w.alarm.enabled());
        QTRY_COMPARE(w.status(), QString("Notifications silenced · Alarm off"));
        // And `pomo quiet off` its D: focus leaves notifications on, and
        // lifts what it silenced.
        QVERIFY(w.control.handle("quiet off"));
        QVERIFY(!w.quiet.enabled());
        QTRY_COMPARE(w.status(), QString("Alarm off"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void closingTheWindowKeepsARunningTimerGoing()
    {
        Window w;
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QSignalSpy quit(&w.engine, &QQmlEngine::quit);
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Space);
        QTest::keyClick(w.window, Qt::Key_Q);
        QTRY_VERIFY(!w.window->isVisible());
        QCOMPARE(quit.count(), 0);
        QVERIFY(w.rig.backend->running());

        // Paused, closing the window is quitting; Ctrl+Q quits either way.
        // The phase is a minute in by then, so the window comes back on the
        // timer each time.
        w.rig.pass(60000);
        w.window->show();
        QTest::keyClick(w.window, Qt::Key_Space);
        QVERIFY(!w.rig.backend->running());
        QTest::keyClick(w.window, Qt::Key_Q);
        QTRY_COMPARE(quit.count(), 1);
        w.window->show();
        QTest::keyClick(w.window, Qt::Key_Space);
        QVERIFY(w.rig.backend->running());
        QTest::keyClick(w.window, Qt::Key_Q, Qt::ControlModifier);
        QTRY_COMPARE(quit.count(), 2);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aWindowClosedWhileAPhaseRunsComesBackOnShow()
    {
        Window w;
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Space);
        QTest::keyClick(w.window, Qt::Key_Q);
        QTRY_VERIFY(!w.window->isVisible());
        QVERIFY(w.rig.backend->running());

        // `pomo`, or the bar, while Pomo runs in the background: the window
        // is back, on the timer that kept going.
        QVERIFY(w.control.handle("show"));
        QTRY_VERIFY(w.window->isVisible());
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QCOMPARE(w.view(), QString("timer"));
        QVERIFY(w.rig.backend->running());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theWindowSaysWhenAPhaseIsWaiting()
    {
        Window w;
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        w.alarm.setEnabled(false);
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(25 * 60000);
        QTRY_COMPARE(w.status(), QString("Time's up. Press Space to start. · Alarm off"));
        QTest::keyClick(w.window, Qt::Key_Space);
        QTRY_COMPARE(w.status(), QString("Alarm off"));
    }

    void thePhasesNameFollowsTheLanguage()
    {
        Window w;
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        const auto phase = [&] {
            const QQuickItem *name = item(w.window->contentItem(), "phase");
            return name ? name->property("text").toString() : QString();
        };
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("timer"));
        QCOMPARE(phase(), QString("Focus"));

        // The name comes from the timer, and changes with the window's own
        // words.
        write(w.rig.dir.filePath("language"), "de\n");
        QTRY_COMPARE(w.status(), QString("? zeigt die Tastenkürzel"));
        QTRY_COMPARE(phase(), QString("Fokus"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aTroubleOfTheTimersFollowsTheLanguage()
    {
        Window w;
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        const auto trouble = [&] {
            const QQuickItem *lines = item(w.window->contentItem(), "trouble");
            return lines && lines->isVisible() ? lines->property("text").toString() : QString();
        };

        // A focus session runs out, and its notification can't be shown.
        w.rig.notifierWorks = false;
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(25 * 60000);
        QTRY_COMPARE(trouble(), QString("Couldn't show a notification: notify-send is missing."));

        // The line comes from the timer, and changes with the window's own
        // words.
        write(w.rig.dir.filePath("language"), "de\n");
        QTRY_COMPARE(w.status(), QString("Die Zeit ist um. Drück die Leertaste, um zu starten."));
        QTRY_COMPARE(trouble(), QString("Benachrichtigung nicht möglich: notify-send fehlt."));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void redoTakesBackAnUndoFromTheKeyboard()
    {
        Window w;
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Plus);
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.rig.backend->total(), 25 * 60);
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(w.rig.backend->total(), 26 * 60);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aHeldKeyActsOnce()
    {
        Window w([](Rig &rig) {
            for (const char *name : {"Essay outline", "Lecture 3", "Problem set 2", "Read chapter 4", ""})
                rig.backend->setTask(name);
        });
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        auto hold = [&](Qt::Key key, const QString &text) {
            QTest::keyPress(w.window, key);
            for (int i = 0; i < 5; ++i) {
                QKeyEvent repeat(QEvent::KeyPress, key, Qt::NoModifier, text, true);
                QCoreApplication::sendEvent(w.window, &repeat);
            }
            QTest::keyRelease(w.window, key);
        };
        // X held marks the task under the cursor done, and not the ones
        // that come under the cursor after it.
        hold(Qt::Key_X, "x");
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Lecture 3", "Problem set 2", "Read chapter 4"}));
        // Delete held takes one task off the task list, the same way.
        hold(Qt::Key_Delete, "");
        QCOMPARE(openTasks(w.rig.dir), (QStringList{"Problem set 2", "Read chapter 4"}));
        // A held opens the line for a name, and is not the name's first
        // letters. Once it is let go, the key is a letter like any other.
        hold(Qt::Key_A, "a");
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        QCOMPARE(w.typed(), QString());
        w.type("aa");
        QCOMPARE(w.typed(), QString("aa"));
        // Esc held gives the name up, and does not leave the task list
        // after that.
        hold(Qt::Key_Escape, "");
        QVERIFY(!w.line());
        QCOMPARE(w.view(), QString("tasks"));
        // E held opens the line with the task's name, and adds nothing to it.
        hold(Qt::Key_E, "e");
        QTRY_VERIFY(w.line() && w.line()->hasActiveFocus());
        QCOMPARE(w.typed(), QString("Problem set 2"));
        QTest::keyClick(w.window, Qt::Key_Escape);
        // T held shows the timer once, and not the task list again.
        hold(Qt::Key_T, "t");
        QCOMPARE(w.view(), QString("timer"));
        hold(Qt::Key_Space, " ");
        QVERIFY(w.rig.backend->running());
        hold(Qt::Key_S, "s");
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));
        hold(Qt::Key_M, "m");
        QVERIFY(!w.alarm.enabled());
        // A minute more or less is the one thing worth holding a key for.
        hold(Qt::Key_Plus, "+");
        QCOMPARE(w.rig.backend->total(), 11 * 60);
    }

    void closingTheShortcutsWithAClickLeavesTheTimerAlone()
    {
        Window w;
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        const QPoint middle(w.window->width() / 2, w.window->height() / 3);
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Question);
        QVERIFY(w.window->property("helpVisible").toBool());
        QTest::mouseClick(w.window, Qt::LeftButton, Qt::NoModifier, middle);
        QVERIFY(!w.window->property("helpVisible").toBool());
        QVERIFY(!w.rig.backend->running());

        // With the shortcuts away, a click on the ring starts the timer.
        QTest::mouseClick(w.window, Qt::LeftButton, Qt::NoModifier, middle);
        QTRY_VERIFY(w.rig.backend->running());
    }

    void theFlatButtonsTakeTheThemesCorners()
    {
        Window w;
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QQuickItem *reset = item(w.window->contentItem(), "reset");
        QVERIFY(reset);
        QCOMPARE(reset->property("background").value<QQuickItem *>()->property("radius").toInt(), w.theme.radius());
    }

    void theButtonsStayInsideANarrowWindow()
    {
        // German's are the widest: at the smallest window they don't fit in
        // one row, so the main button takes its own.
        Window w;
        write(w.rig.dir.filePath("language"), "de\n");
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_T);
        QQuickItem *reset = item(w.window->contentItem(), "reset");
        QQuickItem *skip = item(w.window->contentItem(), "skip");
        QQuickItem *start = item(w.window->contentItem(), "main");
        QQuickItem *done = item(w.window->contentItem(), "done");
        QVERIFY(reset && skip && start && done);
        QTRY_VERIFY(done->isVisible());
        QTRY_COMPARE(skip->property("text").toString(), QString("Überspringen"));
        QTRY_COMPARE(reset->mapToScene(QPointF()).y(), start->mapToScene(QPointF()).y() + (start->height() - reset->height()) / 2);

        w.window->resize(360, 480);
        QTRY_VERIFY(reset->mapToScene(QPointF()).y() > start->mapToScene(QPointF()).y() + start->height() - 1);
        for (QQuickItem *button : {reset, skip, start}) {
            QVERIFY(button->mapToScene(QPointF()).x() >= 0);
            QVERIFY(button->mapToScene(QPointF(button->width(), 0)).x() <= 360);
        }

        // The lines under the time go before a small ring crosses them out.
        w.window->resize(360, 300);
        QTRY_VERIFY(!done->isVisible());
    }

    void theTimersKeysActOnlyWhileItsViewIsUp()
    {
        Window w;
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("timer"));

        // A focus phase paused five minutes in, a minute longer than it
        // began, with a minute more to take back and another to bring back.
        QTest::keyClick(w.window, Qt::Key_Space);
        w.rig.pass(5 * 60000);
        QTest::keyClick(w.window, Qt::Key_Space);
        QTest::keyClick(w.window, Qt::Key_Plus);
        QTest::keyClick(w.window, Qt::Key_Plus);
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.rig.backend->total(), 26 * 60);
        QCOMPARE(w.rig.backend->remaining(), 21 * 60);
        QTRY_COMPARE(w.status(), QString("Press ? for shortcuts"));

        // While the task list is up the timer is out of sight, and not one of
        // its keys acts on it.
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("tasks"));
        QTest::keyClick(w.window, Qt::Key_Space);
        QVERIFY(!w.rig.backend->running());
        QTest::keyClick(w.window, Qt::Key_S);
        QCOMPARE(w.rig.backend->phase(), int(Backend::Focus));
        QTest::keyClick(w.window, Qt::Key_R);
        QCOMPARE(w.rig.backend->remaining(), 21 * 60);
        QTest::keyClick(w.window, Qt::Key_R, Qt::ShiftModifier);
        QCOMPARE(w.status(), QString("Press ? for shortcuts"));
        for (Qt::Key key : {Qt::Key_Plus, Qt::Key_Equal, Qt::Key_Up, Qt::Key_Minus, Qt::Key_Down}) {
            QTest::keyClick(w.window, key);
            QCOMPARE(w.rig.backend->total(), 26 * 60);
        }

        // The window's own keys act whichever view is up, and undo and redo
        // are among them: what they take back is not only the timer's.
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.rig.backend->total(), 25 * 60);
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(w.rig.backend->total(), 26 * 60);
        QTest::keyClick(w.window, Qt::Key_Question);
        QVERIFY(w.window->property("helpVisible").toBool());
        QTest::keyClick(w.window, Qt::Key_Escape);
        QVERIFY(!w.window->property("helpVisible").toBool());
        QTest::keyClick(w.window, Qt::Key_M);
        QCOMPARE(w.status(), QString("Alarm off"));

        // Up again, the timer is back, and every one of those keys acts.
        QTest::keyClick(w.window, Qt::Key_T);
        QCOMPARE(w.view(), QString("timer"));
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(w.rig.backend->total(), 27 * 60);
        QTest::keyClick(w.window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.rig.backend->total(), 26 * 60);
        const QList<QPair<Qt::Key, int>> lengths{
            {Qt::Key_Plus, 27}, {Qt::Key_Equal, 28}, {Qt::Key_Up, 29}, {Qt::Key_Minus, 28}, {Qt::Key_Down, 27}};
        for (const auto &[key, minutes] : lengths) {
            QTest::keyClick(w.window, key);
            QCOMPARE(w.rig.backend->total(), minutes * 60);
        }
        QTest::keyClick(w.window, Qt::Key_R);
        QCOMPARE(w.rig.backend->remaining(), 27 * 60);
        QTest::keyClick(w.window, Qt::Key_R, Qt::ShiftModifier);
        QCOMPARE(w.status(), QString("New cycle"));
        QTest::keyClick(w.window, Qt::Key_Space);
        QVERIFY(w.rig.backend->running());
        QTest::keyClick(w.window, Qt::Key_S);
        QCOMPARE(w.rig.backend->phase(), int(Backend::ShortBreak));

        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void everyShortcutCanBeReadInTheSmallestWindow()
    {
        // German's descriptions are the longest, and wrap in a narrow window.
        Window w;
        write(w.rig.dir.filePath("language"), "de\n");
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        QTRY_COMPARE(w.status(), QString("? zeigt die Tastenkürzel"));
        w.window->resize(360, 480);
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Question);
        QQuickItem *shortcuts = item(w.window->contentItem(), "shortcuts");
        QVERIFY(shortcuts);
        QTRY_COMPARE(w.window->height(), 480);
        QTRY_VERIFY(shortcuts->height() > 0 && shortcuts->mapToScene(QPointF()).y() >= 0
                    && shortcuts->mapToScene(QPointF(0, shortcuts->height())).y() <= 480);

        // The window is too small for all of them, so the first are in sight
        // and the rest are further down.
        const QList<QQuickItem *> keys = items(shortcuts, "key");
        QVERIFY(keys.size() >= 13);
        QTRY_VERIFY(visibleIn(keys.first(), shortcuts));
        QVERIFY(!visibleIn(keys.last(), shortcuts));

        // The arrows go through them, down to the last and back to the first.
        for (int press = 0; press < 60 && !visibleIn(keys.last(), shortcuts); ++press)
            QTest::keyClick(w.window, Qt::Key_Down);
        QVERIFY(visibleIn(keys.last(), shortcuts));
        QVERIFY(!visibleIn(keys.first(), shortcuts));
        for (int press = 0; press < 60 && !visibleIn(keys.first(), shortcuts); ++press)
            QTest::keyClick(w.window, Qt::Key_Up);
        QVERIFY(visibleIn(keys.first(), shortcuts));
        // They were the shortcuts' meanwhile, and not the timer's.
        QCOMPARE(w.rig.backend->total(), 25 * 60);

        // Shown again, the shortcuts start from the top.
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Down);
        QTest::keyClick(w.window, Qt::Key_Escape);
        QTest::keyClick(w.window, Qt::Key_Up);
        QCOMPARE(w.rig.backend->total(), 26 * 60);
        QTest::keyClick(w.window, Qt::Key_Question);
        QTRY_VERIFY(visibleIn(keys.first(), shortcuts));

        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theShortcutsListTheKeysOfBothViews()
    {
        Window w;
        QVERIFY(w.window);
        QVERIFY(QTest::qWaitForWindowExposed(w.window));
        const auto keys = [&] {
            QStringList keys;
            for (QQuickItem *key : items(item(w.window->contentItem(), "shortcuts"), "key"))
                keys << key->property("text").toString();
            return keys;
        };

        // Over the task list, the task list's keys come first.
        QTest::keyClick(w.window, Qt::Key_Question);
        QTRY_COMPARE(keys().mid(0, 8), (QStringList{"↑ ↓ / K J", "Enter", "Esc", "X", "A", "E", "Delete", "F5"}));
        for (const char *key : {"Space", "S", "T", "N", "M", "?", "Q", "Ctrl+Q"})
            QVERIFY2(keys().contains(key), key);
        // X is a key of each view: of the task under the cursor in the one,
        // of the current task in the other.
        QCOMPARE(keys().count("X"), 2);
        // Undo and redo are keys of neither: they come with the window's.
        QCOMPARE(keys().mid(keys().indexOf("T"), 5), (QStringList{"T", "G", "N", "Ctrl+Z", "Ctrl+Shift+Z"}));

        // Over the timer, the timer's do.
        QTest::keyClick(w.window, Qt::Key_Question);
        QTest::keyClick(w.window, Qt::Key_T);
        QTest::keyClick(w.window, Qt::Key_Question);
        QTRY_COMPARE(keys().first(), QString("Space"));
        for (const char *key : {"↑ ↓ / K J", "Enter", "Esc", "T", "N"})
            QVERIFY2(keys().contains(key), key);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }
};

QTEST_MAIN(WindowTests)
#include "window_tests.moc"
