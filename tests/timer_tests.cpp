#include "rig.h"

// The timer itself: its phases and focus sessions, the day's count, the
// history, what undo takes back, and what a restart, a sleeping computer or
// a damaged file leaves of it.
class TimerTests : public PomoTest {
    Q_OBJECT

private slots:
    void startsWithAPausedFocusPhase()
    {
        Rig rig;
        QCOMPARE(rig.backend->phase(), int(Backend::Focus));
        QCOMPARE(rig.backend->remaining(), 25 * 60);
        QVERIFY(!rig.backend->running());
        rig.pass(60000);
        QCOMPARE(rig.backend->remaining(), 25 * 60);
    }

    void countsDownWhileRunningAndHoldsWhilePaused()
    {
        Rig rig;
        rig.backend->toggle();
        rig.pass(90500);
        QCOMPARE(rig.backend->remaining(), 25 * 60 - 90);
        rig.backend->toggle();
        rig.pass(600000);
        QCOMPARE(rig.backend->remaining(), 25 * 60 - 90);
        QVERIFY(rig.backend->progress() > 0.05 && rig.backend->progress() < 0.07);
    }

    void finishedFocusNotifiesAndQueuesABreak()
    {
        Rig rig;
        rig.backend->toggle();
        rig.pass(25 * 60000);
        QCOMPARE(rig.backend->phase(), int(Backend::ShortBreak));
        QCOMPARE(rig.backend->completed(), 1);
        QVERIFY(!rig.backend->running());
        QCOMPARE(rig.backend->remaining(), 5 * 60);
        QCOMPARE(rig.notes, QStringList{"Time for a break"});

        rig.backend->toggle();
        rig.pass(5 * 60000);
        QCOMPARE(rig.backend->phase(), int(Backend::Focus));
        QCOMPARE(rig.notes.last(), QString("Time to focus"));
    }

    void everyFourthBreakIsLong()
    {
        Rig rig;
        for (int i = 0; i < 4; ++i) {
            rig.backend->toggle();
            rig.pass(25 * 60000);
            if (i < 3) { rig.backend->toggle(); rig.pass(5 * 60000); }
        }
        QCOMPARE(rig.backend->phase(), int(Backend::LongBreak));
        QCOMPARE(rig.backend->remaining(), 15 * 60);
        QCOMPARE(rig.backend->completed(), 4);
    }

    void skippingFocusDoesNotCountIt()
    {
        Rig rig;
        rig.backend->skip();
        QCOMPARE(rig.backend->phase(), int(Backend::ShortBreak));
        QCOMPARE(rig.backend->completed(), 0);
        rig.backend->skip();
        QCOMPARE(rig.backend->phase(), int(Backend::Focus));
        QVERIFY(rig.notes.isEmpty());
    }

    void undoBringsBackAnAccidentalReset()
    {
        Rig rig;
        rig.backend->toggle();
        rig.pass(10 * 60000);
        rig.backend->reset();
        QCOMPARE(rig.backend->remaining(), 25 * 60);
        QVERIFY(rig.backend->canUndo());
        rig.backend->undo();
        QCOMPARE(rig.backend->remaining(), 15 * 60);
        rig.backend->redo();
        QCOMPARE(rig.backend->remaining(), 25 * 60);
    }

    void adjustKeepsElapsedTimeAndIsRemembered()
    {
        Rig rig;
        rig.backend->toggle();
        rig.pass(5 * 60000);
        rig.backend->adjust(5);
        QCOMPARE(rig.backend->total(), 30 * 60);
        QCOMPARE(rig.backend->remaining(), 25 * 60);
        // Never shorter than the five minutes already spent.
        rig.backend->adjust(-100);
        QCOMPARE(rig.backend->total(), 5 * 60);
        QCOMPARE(rig.backend->remaining(), 1);

        Backend reopened(rig.dir.filePath("pomo.conf"), [] { return qint64(0); }, [](auto &, auto &) { return true; });
        QCOMPARE(reopened.lengthMinutes(Backend::Focus), 5);
        QCOMPARE(reopened.remaining(), 5 * 60);
    }

    void aNewDayStartsTheCountOver()
    {
        Rig rig;
        for (int i = 0; i < 3; ++i) {
            rig.backend->toggle();
            rig.pass(25 * 60000);
            rig.backend->skip();
        }
        QCOMPARE(rig.backend->cyclePosition(), 4);
        rig.backend->toggle();
        rig.pass(10 * 60000);
        rig.backend->toggle();
        rig.backend.reset();

        // Later the same day everything is as it was left.
        rig.now += 3 * 3600000;
        {
            Rig::Reopen same(rig);
            QCOMPARE(same->completed(), 3);
            QCOMPARE(same->remaining(), 15 * 60);
        }
        // The next day begins with session 1 of 4 and a whole focus phase.
        rig.now += 24 * 3600000;
        Rig::Reopen next(rig);
        QCOMPARE(next->completed(), 0);
        QCOMPARE(next->cyclePosition(), 1);
        QCOMPARE(next->phase(), int(Backend::Focus));
        QCOMPARE(next->remaining(), 25 * 60);
        QVERIFY(!next->running());
    }

    void aPomoLeftOpenOvernightStartsOverAtTheFirstPress()
    {
        Rig rig;
        rig.backend->toggle();
        rig.pass(25 * 60000);
        QCOMPARE(rig.backend->phase(), int(Backend::ShortBreak));
        rig.now += 24 * 3600000;
        rig.awake += 24 * 3600000;

        rig.backend->toggle();
        QCOMPARE(rig.backend->phase(), int(Backend::Focus));
        QCOMPARE(rig.backend->completed(), 0);
        QVERIFY(!rig.backend->running());
        rig.backend->toggle();
        QVERIFY(rig.backend->running());
    }

    void aNewCycleStartsTheCountOverAndCanBeUndone()
    {
        Rig rig;
        rig.backend->toggle();
        rig.pass(25 * 60000);
        rig.backend->newCycle();
        QCOMPARE(rig.backend->completed(), 0);
        QCOMPARE(rig.backend->phase(), int(Backend::Focus));
        rig.backend->undo();
        QCOMPARE(rig.backend->completed(), 1);
        QCOMPARE(rig.backend->phase(), int(Backend::ShortBreak));
    }

    void theLongBreakComesAfterAsManySessionsAsPomoConfSays()
    {
        QTemporaryDir dir;
        writeFile(dir.filePath("pomo.conf"), "[cycle]\nsessions=2\n");
        qint64 now = 1000000;
        Backend backend(dir.filePath("pomo.conf"), [&] { return now; }, [](auto &, auto &) { return true; });
        QCOMPARE(backend.cycleLength(), 2);
        backend.toggle();
        now += 25 * 60000;
        backend.tick();
        QCOMPARE(backend.phase(), int(Backend::ShortBreak));
        backend.skip();
        QCOMPARE(backend.cyclePosition(), 2);
        // Skipping the last focus of a cycle leads to the long break as well.
        backend.skip();
        QCOMPARE(backend.phase(), int(Backend::LongBreak));
        backend.undo();
        backend.toggle();
        now += 25 * 60000;
        backend.tick();
        QCOMPARE(backend.phase(), int(Backend::LongBreak));
    }

    void everyFinishedSessionGoesInTheHistory()
    {
        Rig rig;
        rig.backend->toggle();
        rig.pass(25 * 60000);
        rig.backend->skip();
        rig.backend->skip();  // A skipped focus is not a finished one.
        rig.backend->skip();
        rig.backend->adjust(5);
        rig.backend->toggle();
        rig.pass(30 * 60000);
        QCOMPARE(readFile(rig.backend->historyFile()).count('\n'), 2);

        Backend::Stats stats = Backend::stats(rig.backend->historyFile(), rig.now);
        QCOMPARE(stats.today, 2);
        QCOMPARE(stats.todayMinutes, 55);
        QCOMPARE(stats.week, 2);
        stats = Backend::stats(rig.backend->historyFile(), rig.now + 3 * 24 * 3600000LL);
        QCOMPARE(stats.today, 0);
        QCOMPARE(stats.week, 2);
        stats = Backend::stats(rig.backend->historyFile(), rig.now + 30 * 24 * 3600000LL);
        QCOMPARE(stats.week, 0);
        QCOMPARE(stats.all, 2);
        QCOMPARE(stats.allMinutes, 55);
        // A file that isn't a history counts as none.
        writeFile(rig.backend->historyFile(), "what\n\n2026-13-45T99:00:00\t25\n");
        QCOMPARE(Backend::stats(rig.backend->historyFile(), rig.now).all, 0);
    }

    void holdingMinusEndsThePhaseWithoutShrinkingTheNextOne()
    {
        Rig rig;
        rig.backend->toggle();
        rig.pass(20 * 60000 + 30000);
        for (int i = 0; i < 30; ++i)
            rig.backend->adjust(-1);
        QCOMPARE(rig.backend->remaining(), 30);
        QCOMPARE(rig.backend->total(), 21 * 60);
        QCOMPARE(QSettings(rig.dir.filePath("pomo.conf"), QSettings::IniFormat).value("minutes/focus").toInt(), 21);
    }

    void undoPutsBackTheTimerThatWouldHaveBeen()
    {
        Rig rig;
        rig.backend->toggle();
        rig.pass(10 * 60000);
        rig.backend->adjust(1);
        QCOMPARE(rig.backend->remaining(), 16 * 60);
        // Ten more minutes of work are not handed back with the minute.
        rig.pass(10 * 60000);
        rig.backend->undo();
        QCOMPARE(rig.backend->total(), 25 * 60);
        QCOMPARE(rig.backend->remaining(), 5 * 60);
        QVERIFY(rig.backend->running());
        QCOMPARE(QSettings(rig.dir.filePath("pomo.conf"), QSettings::IniFormat).value("minutes/focus").toInt(), 25);
    }

    void undoDoesNotCountTimeTheTimerStoodStill()
    {
        // A minute added, then a pause: taking the minute back leaves the
        // timer paused where it was.
        Rig rig;
        rig.backend->toggle();
        rig.pass(5 * 60000);
        rig.backend->adjust(1);
        rig.backend->toggle();
        rig.pass(30 * 60000);
        rig.backend->undo();
        QVERIFY(!rig.backend->running());
        QCOMPARE(rig.backend->total(), 25 * 60);
        QCOMPARE(rig.backend->remaining(), 20 * 60);
        rig.backend->redo();
        QVERIFY(!rig.backend->running());
        QCOMPARE(rig.backend->remaining(), 21 * 60);

        // A reset taken back an hour later picks up where the timer stopped.
        rig.backend->toggle();
        rig.pass(60000);
        rig.backend->reset();
        rig.pass(60 * 60000);
        rig.backend->undo();
        QVERIFY(rig.backend->running());
        QCOMPARE(rig.backend->remaining(), 20 * 60);
    }

    void undoDoesNotTakeBackAFinishedSession()
    {
        Rig rig;
        rig.backend->toggle();
        rig.backend->adjust(1);
        rig.pass(26 * 60000);
        QCOMPARE(rig.backend->completed(), 1);
        QVERIFY(!rig.backend->canUndo());
        rig.backend->undo();
        QCOMPARE(rig.backend->completed(), 1);
        QCOMPARE(rig.backend->phase(), int(Backend::ShortBreak));

        // Nor does a redo left over from before the timer was started again.
        rig.backend->reset();
        rig.backend->undo();
        QVERIFY(rig.backend->canRedo());
        rig.backend->toggle();
        QVERIFY(!rig.backend->canRedo());
    }

    void aPressRightAfterThePhaseEndsStillCountsIt()
    {
        // The phase is over but the next tick hasn't noticed yet.
        Rig rig;
        rig.backend->toggle();
        rig.now += 25 * 60000 + 100;
        rig.awake += 25 * 60000 + 100;
        rig.backend->toggle();
        QCOMPARE(rig.backend->completed(), 1);
        QCOMPARE(rig.backend->phase(), int(Backend::ShortBreak));
        QVERIFY(!rig.backend->running());
        QCOMPARE(rig.notes, QStringList{"Time for a break"});
    }

    void aLengthThatIsNotANumberKeepsTheUsualOne()
    {
        QTemporaryDir dir;
        writeFile(dir.filePath("pomo.conf"), "[minutes]\nfocus=45m\nshort_break=\nlong_break=20\n");
        Backend backend(dir.filePath("pomo.conf"), [] { return qint64(1000000); }, [](auto &, auto &) { return true; });
        QCOMPARE(backend.lengthMinutes(Backend::Focus), 25);
        QCOMPARE(backend.lengthMinutes(Backend::ShortBreak), 5);
        QCOMPARE(backend.lengthMinutes(Backend::LongBreak), 20);
        QCOMPARE(backend.remaining(), 25 * 60);

        // Out of range is still a number, and is brought into range.
        writeFile(dir.filePath("pomo.conf"), "[minutes]\nfocus=0\nshort_break=500\n");
        Backend clamped(dir.filePath("pomo.conf"), [] { return qint64(1000000); }, [](auto &, auto &) { return true; });
        QCOMPARE(clamped.lengthMinutes(Backend::Focus), 1);
        QCOMPARE(clamped.lengthMinutes(Backend::ShortBreak), 180);
    }

    void aLengthEditedWhilePomoWasClosedAppliesToTheWaitingPhase()
    {
        Rig rig;
        rig.backend->skip();
        rig.backend->skip();  // A fresh focus, saved as 25 minutes.
        rig.backend.reset();
        QSettings(rig.dir.filePath("pomo.conf"), QSettings::IniFormat).setValue("minutes/focus", 50);

        Rig::Reopen reopened(rig);
        QCOMPARE(reopened->total(), 50 * 60);
        QCOMPARE(reopened->remaining(), 50 * 60);
        reopened->adjust(1);
        QCOMPARE(reopened->total(), 51 * 60);
        QCOMPARE(reopened->remaining(), 51 * 60);
    }

    void aPhaseUnderWayKeepsItsLengthWhenPomoConfChanges()
    {
        Rig rig;
        rig.backend->toggle();
        rig.pass(10 * 60000);
        rig.backend->toggle();
        rig.backend.reset();
        QSettings(rig.dir.filePath("pomo.conf"), QSettings::IniFormat).setValue("minutes/focus", 50);

        Rig::Reopen reopened(rig);
        QCOMPARE(reopened->total(), 25 * 60);
        QCOMPARE(reopened->remaining(), 15 * 60);
        // Total and time left move together from there.
        reopened->adjust(1);
        QCOMPARE(reopened->total(), 26 * 60);
        QCOMPARE(reopened->remaining(), 16 * 60);
    }

    void theSystemTimeSetBackDoesNotStretchThePhase()
    {
        Rig rig;
        rig.backend->toggle();
        rig.pass(10 * 60000);
        rig.sleep(-3600000);
        QCOMPARE(rig.backend->remaining(), 15 * 60);
        rig.pass(15 * 60000);
        QCOMPARE(rig.backend->completed(), 1);
    }

    void focusWaitsWhileTheComputerSleeps()
    {
        Rig rig;
        rig.backend->toggle();
        rig.pass(60000);
        rig.sleep(8 * 3600000);
        // Nobody focused through the night: nothing is counted or announced.
        QCOMPARE(rig.backend->phase(), int(Backend::Focus));
        QVERIFY(!rig.backend->running());
        QCOMPARE(rig.backend->remaining(), 24 * 60);
        QCOMPARE(rig.backend->completed(), 0);
        QVERIFY(rig.notes.isEmpty());

        // A break is time away anyway, so it runs out while asleep.
        rig.backend->toggle();
        rig.pass(24 * 60000);
        rig.backend->toggle();
        rig.sleep(3600000);
        QCOMPARE(rig.backend->phase(), int(Backend::Focus));
        QCOMPARE(rig.backend->completed(), 1);
    }

    void reportsATimerItCannotSave()
    {
        Rig rig;
        QVERIFY(rig.backend->error().isEmpty());
        // A folder where the file should be: nothing can be written there.
        QFile::remove(rig.backend->stateFile());
        QVERIFY(QDir().mkpath(rig.backend->stateFile() + "/in-the-way"));
        rig.backend->toggle();
        QVERIFY(rig.backend->error().contains("Couldn't save the timer"));

        // The next save that works takes the complaint back.
        QVERIFY(QDir(rig.backend->stateFile()).removeRecursively());
        rig.backend->toggle();
        QVERIFY(rig.backend->error().isEmpty());
    }

    void aRunningTimerWithNoEndTimeWaitsInstead()
    {
        Rig rig;
        const QString path = rig.backend->stateFile();
        rig.backend.reset();
        write(path, R"({"phase":0,"running":true,"totalMs":1500000,"remainingMs":600000,"completed":2,"savedAt":)"
                        + QByteArray::number(rig.now) + "}");
        Rig::Reopen reopened(rig);
        QCOMPARE(reopened->phase(), int(Backend::Focus));
        QVERIFY(!reopened->running());
        QCOMPARE(reopened->completed(), 2);
        QCOMPARE(reopened->remaining(), 10 * 60);
    }

    void aRunningPhaseKeepsCountingWhilePomoIsClosed()
    {
        Rig rig;
        rig.backend->toggle();
        rig.pass(10 * 60000);
        rig.backend.reset();  // Closed, or crashed.

        rig.now += 5 * 60000;
        Rig::Reopen reopened(rig);
        QVERIFY(reopened->running());
        QCOMPARE(reopened->phase(), int(Backend::Focus));
        QCOMPARE(reopened->remaining(), 10 * 60);

        rig.now += 10 * 60000;
        rig.awake += 10 * 60000;
        reopened->tick();
        QCOMPARE(reopened->phase(), int(Backend::ShortBreak));
        QCOMPARE(reopened->completed(), 1);
        QCOMPARE(rig.notes, QStringList{"Time for a break"});
    }

    void aPhaseThatEndedWhilePomoWasClosedCounts()
    {
        Rig rig;
        rig.backend->toggle();
        rig.pass(60000);
        rig.backend.reset();

        rig.now += 3 * 3600000;
        Rig::Reopen reopened(rig);
        QCOMPARE(reopened->phase(), int(Backend::ShortBreak));
        QCOMPARE(reopened->completed(), 1);
        QVERIFY(!reopened->running());
        QCOMPARE(reopened->remaining(), 5 * 60);
        // Hours late, a notification would only be noise.
        QVERIFY(rig.notes.isEmpty());
    }

    void sessionsAndPausedTimeSurviveARestart()
    {
        Rig rig;
        for (int i = 0; i < 2; ++i) {
            rig.backend->toggle();
            rig.pass(25 * 60000);
            rig.backend->toggle();
            rig.pass(5 * 60000);
        }
        rig.backend->toggle();
        rig.pass(7 * 60000);
        rig.backend->toggle();
        rig.backend.reset();

        rig.now += 3600000;
        Rig::Reopen reopened(rig);
        QCOMPARE(reopened->completed(), 2);
        QCOMPARE(reopened->cyclePosition(), 3);
        QVERIFY(!reopened->running());
        QCOMPARE(reopened->remaining(), 18 * 60);
    }

    void aDamagedStateFileStartsFresh()
    {
        Rig rig;
        rig.backend->toggle();
        const QString path = rig.backend->stateFile();
        rig.backend.reset();
        write(path, "{\"phase\": 7, \"totalMs\": -1}");

        Rig::Reopen reopened(rig);
        QCOMPARE(reopened->phase(), int(Backend::Focus));
        QVERIFY(!reopened->running());
        QCOMPARE(reopened->remaining(), 25 * 60);
    }
};

QTEST_MAIN(TimerTests)
#include "timer_tests.moc"
