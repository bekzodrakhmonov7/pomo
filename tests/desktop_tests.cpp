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

// What a description says: a line for each field that isn't left alone,
// with the path or the program it names, or the switch it turns. A new field
// of Desktop needs its line here.
static QStringList fields(const Desktop &desktop)
{
    QStringList lines;
    const std::pair<const char *, QString> paths[] = {
        {"languageFile", desktop.languageFile}, {"themeDirectory", desktop.themeDirectory},
        {"runtimeDirectory", desktop.runtimeDirectory}, {"alarmPlayer", desktop.alarmPlayer},
        {"quietShell", desktop.quietShell}, {"controlShell", desktop.controlShell}, {"gh", desktop.gh},
        {"hyprctl", desktop.hyprctl}, {"hyprlandEvents", desktop.hyprlandEvents}};
    for (const auto &[field, path] : paths) {
        if (!path.isEmpty())
            lines << QString(field) + " " + path;
    }
    if (desktop.githubOffline)
        lines << "githubOffline";
    if (!desktop.hooks)
        lines << "no hooks";
    return lines;
}

// The description of the desktop a Pomo runs on, as the app takes it for the
// desktop and for a look. These tests look programs up, and run none. What
// the app's description names depends on whether the session is Hyprland's,
// so each test says which it means.
class DesktopTests : public PomoTest {
    Q_OBJECT

private slots:
    void theAppsDesktopHasOmarchyShellRefreshTheBar()
    {
        StandIns path;
        const Hyprland none;
        QCOMPARE(fields(Desktop::ofThisComputer()),
                 QStringList{"controlShell " + path.dir.filePath("omarchy-shell")});
    }

    void withoutOmarchyShellTheAppsDesktopRefreshesNoBar()
    {
        StandIns path({"omarchy-shell"});
        const Hyprland none;
        QCOMPARE(fields(Desktop::ofThisComputer()), QStringList());
    }

    void theAppsDesktopAsksHyprlandOnlyInAHyprlandSession()
    {
        StandIns path;
        const QString shell = "controlShell " + path.dir.filePath("omarchy-shell");
        {
            // hyprctl by its bare name, and the event socket of the instance
            // in the runtime folder, which in a test program is the guard's.
            const Hyprland hyprland("pomo-tests");
            QCOMPARE(fields(Desktop::ofThisComputer()),
                     (QStringList{shell, "hyprctl hyprctl",
                                  "hyprlandEvents " + guard.runtime + "/hypr/pomo-tests/.socket2.sock"}));
        }
        const Hyprland none;
        QCOMPARE(fields(Desktop::ofThisComputer()), QStringList{shell});
    }

    void aLookRunsNoGhAndNoHooksAndHandsTrueForThePlayerAndTheShell()
    {
        // Every program is there to be found, and a look names none.
        StandIns path;
        const Hyprland none;
        QCOMPARE(fields(Desktop::forALook("/tmp/look")),
                 (QStringList{"runtimeDirectory /tmp/look/run", "alarmPlayer true", "quietShell true", "githubOffline",
                              "no hooks"}));
    }

    void aLookKeepsTheRoundingOfTheHyprlandItIsDrawnOn()
    {
        // The hyprctl and the event socket the app's description names, and
        // no other program of the desktop.
        StandIns path;
        const Hyprland hyprland("pomo-tests");
        QCOMPARE(fields(Desktop::forALook("/tmp/look")),
                 (QStringList{"runtimeDirectory /tmp/look/run", "alarmPlayer true", "quietShell true", "hyprctl hyprctl",
                              "hyprlandEvents " + guard.runtime + "/hypr/pomo-tests/.socket2.sock", "githubOffline",
                              "no hooks"}));
    }
};

QTEST_MAIN(DesktopTests)
#include "desktop_tests.moc"
