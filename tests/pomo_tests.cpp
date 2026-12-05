#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>
#include <QtConcurrent>
#include <memory>

#include "backend.h"
#include "control.h"
#include <QJsonDocument>
#include <QJsonObject>
#include "theme.h"
#include "translator.h"

// A fake clock and notifier, so a 25-minute phase passes instantly.
struct Rig {
    QTemporaryDir dir;
    qint64 now = 1000000;
    QStringList notes;
    bool notifierWorks = true;
    std::unique_ptr<Backend> backend;
    Rig() {
        backend = std::make_unique<Backend>(dir.filePath("pomo.conf"), [this] { return now; },
            [this](const QString &title, const QString &) { notes << title; return notifierWorks; });
    }
    void pass(qint64 ms) { now += ms; backend->tick(); }

    // A new Pomo started on the same files and clock.
    struct Reopen : std::unique_ptr<Backend> {
        explicit Reopen(Rig &rig)
            : std::unique_ptr<Backend>(std::make_unique<Backend>(rig.dir.filePath("pomo.conf"),
                  [&rig] { return rig.now; },
                  [&rig](const QString &title, const QString &) { rig.notes << title; return true; })) {}
    };
};

class PomoTests : public QObject {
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
        rig.backend->adjust(-100);
        QCOMPARE(rig.backend->total(), 60);
        QCOMPARE(rig.backend->remaining(), 1);

        Backend reopened(rig.dir.filePath("pomo.conf"), [] { return qint64(0); }, [](auto &, auto &) { return true; });
        QCOMPARE(reopened.lengthMinutes(Backend::Focus), 1);
        QCOMPARE(reopened.remaining(), 60);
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

    void controlPublishesStateForTheBar()
    {
        Rig rig;
        QTemporaryDir runtime;
        QString path;
        {
            Control control(rig.backend.get(), runtime.path());
            path = control.statePath();
            auto read = [&] {
                QFile file(path);
                return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
            };
            QCOMPARE(read().value("phase").toString(), QString("focus"));
            QCOMPARE(read().value("running").toBool(), false);
            QCOMPARE(read().value("remaining").toInt(), 25 * 60);
            QCOMPARE(qint64(read().value("pid").toDouble()), QCoreApplication::applicationPid());

            QVERIFY(control.handle("toggle"));
            QCOMPARE(read().value("running").toBool(), true);
            QCOMPARE(qint64(read().value("endsAt").toDouble()), rig.now + 25 * 60000);

            QVERIFY(control.handle("skip"));
            QCOMPARE(read().value("phase").toString(), QString("short_break"));
            QVERIFY(!control.handle("rm -rf"));
        }
        QVERIFY(!QFile::exists(path));
    }

    void controlAnswersOverTheSocket()
    {
        Rig rig;
        QTemporaryDir runtime;
        Control control(rig.backend.get(), runtime.path());
        QVERIFY(control.listening());

        // send() blocks, so the server side needs the event loop running.
        QFuture<bool> sent = QtConcurrent::run([&] { return Control::send("toggle", runtime.path()); });
        QTRY_VERIFY(sent.isFinished());
        QVERIFY(sent.result());
        QVERIFY(rig.backend->running());
        QVERIFY(!Control::send("toggle", runtime.path() + "/nowhere"));
    }

    void reportsAMissingNotifier()
    {
        Rig rig;
        rig.notifierWorks = false;
        rig.backend->toggle();
        rig.pass(25 * 60000);
        QVERIFY(!rig.backend->error().isEmpty());
    }

    void themeFallsBack()
    {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QString("black"));
    }

    void themeReadsAccent()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("theme");
        QFile colors(dir.path() + "/theme/colors.toml");
        QVERIFY(colors.open(QIODevice::WriteOnly));
        colors.write("accent = \"#112233\"\n");
        colors.close();

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#112233"));
        QCOMPARE(theme.accentForeground(), QString("white"));
    }

    void themeFollowsTheTerminalBackground()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("theme");
        write(dir.path() + "/theme/colors.toml",
              "mode = \"light\"\naccent = \"#112233\"\nbackground = \"#fafafa\"\nforeground = \"#222222\"\n");
        Theme theme(dir.path());
        QCOMPARE(theme.background(), QString("#fafafa"));
        QCOMPARE(theme.foreground(), QString("#222222"));
        QVERIFY(!theme.dark());

        write(dir.path() + "/theme/colors.toml", "accent = \"#112233\"\nbackground = \"#0c0b0c\"\n");
        QTRY_COMPARE(theme.background(), QString("#0c0b0c"));
        QVERIFY(theme.dark());
    }

    void themeFallsBackToADarkBackground()
    {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.background(), QString("#0e0e10"));
        QVERIFY(theme.dark());
    }

    void themeFollowsHyprlandRounding()
    {
        QTemporaryDir dir;
        const QString response = dir.filePath("response.json"), command = dir.filePath("hyprctl");
        auto write = [](const QString &path, const QByteArray &data) {
            QFile file(path);
            return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
        };
        QVERIFY(write(command, "#!/bin/sh\ncat '" + response.toUtf8() + "'\n"));
        QVERIFY(QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        QVERIFY(write(response, "{\"int\":0}"));

        Theme theme(dir.path(), nullptr, command);
        QCOMPARE(theme.radius(), 0);
        QVERIFY(write(response, "{\"int\":6}"));
        QTRY_COMPARE(theme.radius(), 6);
    }

    void translatorFallsBackToEnglish()
    {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile()
    {
        QTemporaryDir dir;
        write(dir.path() + "/language", "pt-BR\n");
        write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})");
        write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})");

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorPicksPluralForms()
    {
        QTemporaryDir dir;
        write(dir.path() + "/language", "ru\n");
        write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"}})");
        write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})");

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        QCOMPARE(Translator::pluralCategory("ar", 11), QString("many"));
        QCOMPARE(Translator::pluralCategory("ja", 1), QString("other"));
    }

private:
    static void write(const QString &path, const QByteArray &contents)
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(contents);
    }
};

QTEST_MAIN(PomoTests)
#include "pomo_tests.moc"
