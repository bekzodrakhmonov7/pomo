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

// What a description says: a line for each field that isn't left alone,
// with the path or the program it names, or the switch it turns. A new field
// of Desktop needs its line here.
static QStringList fields(const Desktop &desktop)
{
    QStringList lines;
    const std::pair<const char *, QString> paths[] = {
        {"languageFile", desktop.languageFile}, {"themeDirectory", desktop.themeDirectory},
        {"runtimeDirectory", desktop.runtimeDirectory}, {"alarmPlayer", desktop.alarmPlayer},
        {"alarmDisplay", desktop.alarmDisplay}, {"quietShell", desktop.quietShell},
        {"controlShell", desktop.controlShell}, {"gh", desktop.gh},
        {"hookRunner", desktop.hookRunner}, {"hooksDirectory", desktop.hooksDirectory},
        {"hyprctl", desktop.hyprctl}, {"hyprlandEvents", desktop.hyprlandEvents}};
    for (const auto &[field, path] : paths) {
        if (!path.isEmpty())
            lines << QString(field) + " " + path;
    }
    if (desktop.githubOffline)
        lines << "githubOffline";
    return lines;
}

// The description of the desktop a Pomo runs on, as the app takes it for the
// desktop and for a look. These tests look programs up, and run none. What
// the app's description names depends on whether the session is Hyprland's,
// so each test of a whole description says which it means.
class DesktopTests : public PomoTest {
    Q_OBJECT

private slots:
    void theAppsDesktopHasOmarchyShellRefreshTheBar()
    {
        StandIns path;
        const Hyprland none;
        // The alarm's player and display by their bare names, omarchy-hook by
        // its own, and Omarchy's hooks folder under the home folder, which in
        // a test program is the guard's.
        QCOMPARE(fields(Desktop::ofThisComputer()),
                 (QStringList{"alarmPlayer pw-play", "alarmDisplay omarchy-osd",
                              "controlShell " + path.dir.filePath("omarchy-shell"), "hookRunner omarchy-hook",
                              "hooksDirectory " + guard.home + "/.config/omarchy/hooks"}));
    }

    void withoutOmarchyShellTheAppsDesktopRefreshesNoBar()
    {
        StandIns path({"omarchy-shell"});
        const Hyprland none;
        QCOMPARE(fields(Desktop::ofThisComputer()),
                 (QStringList{"alarmPlayer pw-play", "alarmDisplay omarchy-osd", "hookRunner omarchy-hook",
                              "hooksDirectory " + guard.home + "/.config/omarchy/hooks"}));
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

    void theAppsDesktopAsksHyprlandOnlyInAHyprlandSession()
    {
        StandIns path;
        const QString player = "alarmPlayer pw-play", display = "alarmDisplay omarchy-osd";
        const QString shell = "controlShell " + path.dir.filePath("omarchy-shell");
        const QString runner = "hookRunner omarchy-hook";
        const QString hooks = "hooksDirectory " + guard.home + "/.config/omarchy/hooks";
        {
            // hyprctl by its bare name, and the event socket of the instance
            // in the runtime folder, which in a test program is the guard's.
            const Hyprland hyprland("pomo-tests");
            QCOMPARE(fields(Desktop::ofThisComputer()),
                     (QStringList{player, display, shell, runner, hooks, "hyprctl hyprctl",
                                  "hyprlandEvents " + guard.runtime + "/hypr/pomo-tests/.socket2.sock"}));
        }
        const Hyprland none;
        QCOMPARE(fields(Desktop::ofThisComputer()), (QStringList{player, display, shell, runner, hooks}));
    }

    void aLookRunsNoGhNoHooksAndNoAlarmAndHandsTrueForTheShell()
    {
        // Every program is there to be found, and a look names none.
        StandIns path;
        const Hyprland none;
        QCOMPARE(fields(Desktop::forALook("/tmp/look")),
                 (QStringList{"runtimeDirectory /tmp/look/run", "quietShell true", "githubOffline"}));
    }

    void aLookKeepsTheRoundingOfTheHyprlandItIsDrawnOn()
    {
        // The hyprctl and the event socket the app's description names, and
        // no other program of the desktop.
        StandIns path;
        const Hyprland hyprland("pomo-tests");
        QCOMPARE(fields(Desktop::forALook("/tmp/look")),
                 (QStringList{"runtimeDirectory /tmp/look/run", "quietShell true", "hyprctl hyprctl",
                              "hyprlandEvents " + guard.runtime + "/hypr/pomo-tests/.socket2.sock", "githubOffline"}));
    }
};

QTEST_MAIN(DesktopTests)
#include "desktop_tests.moc"
