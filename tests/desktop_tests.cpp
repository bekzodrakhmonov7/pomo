#include "rig.h"

// A PATH of nothing but stand-ins for the programs of the desktop: one for
// each of Desktop::programs but those left out, which does nothing but fail.
// What the app's description looks for is found here or nowhere, whatever
// the computer that runs the tests has on its own PATH, which is put back
// when this goes.
struct StandIns {
    QTemporaryDir dir;
    QByteArray before = qgetenv("PATH");
    explicit StandIns(const QStringList &leftOut = {}) {
        for (const char *program : Desktop::programs) {
            if (!leftOut.contains(program))
                script(dir.filePath(program), "exit 1\n");
        }
        qputenv("PATH", dir.path().toUtf8());
    }
    ~StandIns() { qputenv("PATH", before); }
};

// A variable of the environment set while this lasts, and put back when it
// goes: in a test program, to what the guard set.
struct Variable {
    const char *name;
    const QByteArray before;
    Variable(const char *name, const QString &value) : name(name), before(qgetenv(name))
    {
        qputenv(name, value.toUtf8());
    }
    ~Variable() { qputenv(name, before); }
};

// A stand-in for a program of the desktop, under its name in a folder of
// the test's own, handed by its full path: not the guard's, and on no PATH.
// It notes the arguments of its last call, one to a line.
struct Noting {
    QTemporaryDir dir;
    QString said = dir.filePath("said");
    QString program;
    explicit Noting(const char *name)
        : program(script(dir.filePath(name), "printf '%s\\n' \"$@\" > '" + said.toUtf8() + "'\n")) {}
    QStringList arguments() const { return readFile(said).split('\n', Qt::SkipEmptyParts); }
};

// What a description says: a line for each field that isn't left alone,
// with the path or the program it names. A new field of Desktop needs its
// line here.
static QStringList fields(const Desktop &desktop)
{
    QStringList lines;
    const std::pair<const char *, QString> paths[] = {
        {"languageFile", desktop.languageFile}, {"themeDirectory", desktop.themeDirectory},
        {"runtimeDirectory", desktop.runtimeDirectory}, {"alarmPlayer", desktop.alarmPlayer},
        {"alarmDisplay", desktop.alarmDisplay}, {"shell", desktop.shell}, {"gh", desktop.gh},
        {"hookRunner", desktop.hookRunner}, {"hooksDirectory", desktop.hooksDirectory},
        {"notificationSender", desktop.notificationSender}, {"hyprctl", desktop.hyprctl},
        {"hyprlandEvents", desktop.hyprlandEvents}};
    for (const auto &[field, path] : paths) {
        if (!path.isEmpty())
            lines << QString(field) + " " + path;
    }
    return lines;
}

// The description of the desktop a Pomo runs on, as the app takes it for the
// desktop and for a look, and the notifier and the dismisser it hands the
// timer. These tests look programs up, and run none but stand-ins of their
// own that note how they were run. What the app's description names depends
// on whether the session is Hyprland's, so each test of a whole description
// says which it means.
class DesktopTests : public PomoTest {
    Q_OBJECT

private slots:
    void theAppsDesktopHasOmarchyShellSilenceNotificationsAndRefreshTheBar()
    {
        StandIns path;
        const Hyprland none;
        // The alarm's player and display, the shell, gh and omarchy-hook by
        // their bare names, Omarchy's hooks folder under the home folder,
        // which in a test program is the guard's, and Omarchy's notification
        // sender by its bare name.
        QCOMPARE(fields(Desktop::ofThisComputer()),
                 (QStringList{"alarmPlayer pw-play", "alarmDisplay omarchy-osd", "shell omarchy-shell", "gh gh",
                              "hookRunner omarchy-hook", "hooksDirectory " + guard.home + "/.config/omarchy/hooks",
                              "notificationSender omarchy-notification-send"}));
    }

    void theAppsDesktopNamesOmarchyShellWhereItIsMissing()
    {
        // By its bare name, looked up on the PATH each time it starts: one
        // installed while Pomo is open is found at its next use, and until
        // then quiet focus says that it couldn't silence notifications.
        StandIns path({"omarchy-shell"});
        QCOMPARE(Desktop::ofThisComputer().shell, QString("omarchy-shell"));
    }

    void theAppsDesktopHasTheAlarmRingThroughPwPlayOrElsePaplay()
    {
        // Chosen as Pomo starts, and named by their bare names, which are
        // looked up on the PATH each time the alarm rings or shows itself:
        // omarchy-osd shows it while it is off.
        const auto alarm = [] {
            const Desktop desktop = Desktop::ofThisComputer();
            return QStringList{desktop.alarmPlayer, desktop.alarmDisplay};
        };
        {
            StandIns path;
            QCOMPARE(alarm(), (QStringList{"pw-play", "omarchy-osd"}));
        }
        {
            StandIns path({"pw-play"});
            QCOMPARE(alarm(), (QStringList{"paplay", "omarchy-osd"}));
        }
        // With neither player and no display, pw-play and omarchy-osd all the
        // same: one installed later is found when the alarm next needs it,
        // and until then the window says that pw-play is missing.
        StandIns path({"pw-play", "paplay", "omarchy-osd"});
        QCOMPARE(alarm(), (QStringList{"pw-play", "omarchy-osd"}));
    }

    void theAppsDesktopFindsTheHooksFolderFromTheHomeFolder()
    {
        // Where omarchy-hook looks for the hooks, whatever the config folder
        // variable says. The guard's config folder is in its home, so here
        // the two are moved apart.
        QTemporaryDir home, config;
        const Variable homeFolder("HOME", home.path()), configFolder("XDG_CONFIG_HOME", config.path());
        QCOMPARE(Desktop::ofThisComputer().hooksDirectory, home.path() + "/.config/omarchy/hooks");
    }

    void theAppsDesktopSendsNotificationsThroughOmarchysSenderOrElseNotifySend()
    {
        // Chosen as Pomo starts, and named by its bare name, which is looked
        // up on the PATH each time a notification is sent.
        {
            StandIns path;
            QCOMPARE(Desktop::ofThisComputer().notificationSender, QString("omarchy-notification-send"));
        }
        {
            StandIns path({"omarchy-notification-send"});
            QCOMPARE(Desktop::ofThisComputer().notificationSender, QString("notify-send"));
        }
        // With neither, notify-send all the same: one installed later is
        // found at the next notification, and until then the window says
        // that notify-send is missing.
        StandIns path({"omarchy-notification-send", "notify-send"});
        QCOMPARE(Desktop::ofThisComputer().notificationSender, QString("notify-send"));
    }

    void theAppsDesktopAsksHyprlandOnlyInAHyprlandSession()
    {
        StandIns path;
        const QString player = "alarmPlayer pw-play", display = "alarmDisplay omarchy-osd";
        const QString shell = "shell omarchy-shell", gh = "gh gh";
        const QString runner = "hookRunner omarchy-hook";
        const QString hooks = "hooksDirectory " + guard.home + "/.config/omarchy/hooks";
        const QString sender = "notificationSender omarchy-notification-send";
        {
            // hyprctl by its bare name, and the event socket of the instance
            // in the runtime folder, which in a test program is the guard's.
            const Hyprland hyprland("pomo-tests");
            QCOMPARE(fields(Desktop::ofThisComputer()),
                     (QStringList{player, display, shell, gh, runner, hooks, sender, "hyprctl hyprctl",
                                  "hyprlandEvents " + guard.runtime + "/hypr/pomo-tests/.socket2.sock"}));
        }
        const Hyprland none;
        QCOMPARE(fields(Desktop::ofThisComputer()), (QStringList{player, display, shell, gh, runner, hooks, sender}));
    }

    void aLookNamesNoProgramThatActs()
    {
        // Every program is there to be found, and a look names none: no gh,
        // no shell, no hooks, nothing of the alarm's and no sender, so its
        // timer is handed no notifier and no dismisser.
        StandIns path;
        const Hyprland none;
        const Desktop look = Desktop::forALook("/tmp/look");
        QCOMPARE(fields(look), QStringList{"runtimeDirectory /tmp/look/run"});
        QVERIFY(!look.notifier());
        QVERIFY(!look.dismisser());
    }

    void aLookKeepsTheRoundingOfTheHyprlandItIsDrawnOn()
    {
        // The hyprctl and the event socket the app's description names, and
        // no other program of the desktop.
        StandIns path;
        const Hyprland hyprland("pomo-tests");
        QCOMPARE(fields(Desktop::forALook("/tmp/look")),
                 (QStringList{"runtimeDirectory /tmp/look/run", "hyprctl hyprctl",
                              "hyprlandEvents " + guard.runtime + "/hypr/pomo-tests/.socket2.sock"}));
    }

    void aNotificationThroughOmarchysSenderStaysWithAStartButtonInTheLanguageOfTheMoment()
    {
        Noting omarchys("omarchy-notification-send");
        Desktop desktop;
        desktop.notificationSender = omarchys.program;
        // Made as the app makes it, before any language is installed.
        const Backend::Notifier notify = desktop.notifier();
        QVERIFY(notify);
        const QStringList sticky = {"--app-name", "Pomo", "-i", "pomo", "-u", "normal", "--sticky",
                                    "Time for a break", "Focus session done. Take 5 minutes off.", "--action"};
        QVERIFY(notify("Time for a break", "Focus session done. Take 5 minutes off."));
        QTRY_COMPARE(omarchys.arguments(), (sticky + QStringList{"Start", "pomo", "start"}));

        // The button's text is translated as each notification is sent. The
        // timer has translated the title and the body by then.
        QTemporaryDir dir;
        write(dir.filePath("language"), "fr\n");
        Translator french(dir.filePath("language"));
        QCoreApplication::installTranslator(&french);
        QVERIFY(notify("Time for a break", "Focus session done. Take 5 minutes off."));
        QTRY_COMPARE(omarchys.arguments(), (sticky + QStringList{"Démarrer", "pomo", "start"}));
    }

    void aNotificationThroughNotifySendIsAPlainOne()
    {
        Noting notifySend("notify-send");
        Desktop desktop;
        desktop.notificationSender = notifySend.program;
        const Backend::Notifier notify = desktop.notifier();
        QVERIFY(notify);
        QVERIFY(notify("Time to focus", "Break's over. Press Space in Pomo to start."));
        QTRY_COMPARE(notifySend.arguments(), (QStringList{"--app-name=Pomo", "--icon=pomo", "Time to focus",
                                                          "Break's over. Press Space in Pomo to start."}));
    }

    void anAnsweredNotificationIsTakenDownThroughTheShellByItsTitle()
    {
        Noting shell("omarchy-shell");
        Desktop desktop;
        desktop.shell = shell.program;
        const Backend::Dismisser dismiss = desktop.dismisser();
        QVERIFY(dismiss);
        dismiss("Time for a break");
        QTRY_COMPARE(shell.arguments(), (QStringList{"-q", "notifications", "dismiss", "Time for a break"}));
    }

    void withNeitherSenderInstalledTheTimerSaysItCouldntShowANotification()
    {
        // The app's description names notify-send, which then can't be
        // started: the timer that sends through it says so, as the window
        // shows it.
        StandIns path({"omarchy-notification-send", "notify-send"});
        const Desktop desktop = Desktop::ofThisComputer();
        QTemporaryDir dir;
        qint64 now = march(10, 12);
        Backend timer(dir.filePath("pomo.conf"), [&now] { return now; }, desktop.notifier());
        timer.toggle();
        now += 25 * 60000;
        timer.tick();
        QVERIFY(timer.waiting());
        QCOMPARE(timer.error(), QString("Couldn't show a notification: notify-send is missing."));
    }

    void withGhNotInstalledTheSourceSaysSoUntilOneIsInstalled()
    {
        // The app's description names gh by its bare name all the same, and
        // it is looked up on the PATH each time it is run: the GitHub source
        // switched on says that it is not installed.
        StandIns path({"gh"});
        const Desktop desktop = Desktop::ofThisComputer();
        QCOMPARE(desktop.gh, QString("gh"));
        QTemporaryDir dir;
        write(dir.filePath("pomo.conf"), "[github]\nenabled=true\n");
        Backend timer(dir.filePath("pomo.conf"));
        GitHub source(&timer, desktop.gh);
        source.refresh();
        QTRY_COMPARE(source.error(), QString("Couldn't refresh the issues: gh is not installed."));

        // One installed while Pomo is open is found at its next use: a
        // stand-in of the test's own, which notes that it was asked and
        // answers that no issue is assigned to me.
        const QString asked = dir.filePath("asked");
        script(path.dir.filePath("gh"), "echo \"$1 $2\" >> '" + asked.toUtf8() + "'\necho '[]'\n");
        source.refresh();
        QTRY_COMPARE(readFile(asked), QString("search issues\n"));
        QTRY_COMPARE(source.error(), QString());
    }
};

QTEST_MAIN(DesktopTests)
#include "desktop_tests.moc"
