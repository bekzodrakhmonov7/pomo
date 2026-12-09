#include "rig.h"

// The bar widget and its card: what they read of the state Pomo publishes,
// how they draw text, their catalogs, and the version they ship with.
class WidgetTests : public PomoTest {
    Q_OBJECT

private slots:
    void theBarReadsTheStatePomoPublishes()
    {
        Rig rig;
        QTemporaryDir runtime;
        Alarm alarm(rig.backend.get(), "true");
        Quiet quiet(rig.backend.get(), "true");
        Control control(rig.backend.get(), runtime.path());
        control.attach(&alarm, &quiet);
        control.handle("alarm off");
        control.handle("toggle");
        rig.pass(10 * 60000);

        BarModel model;
        QVERIFY2(model.object, qPrintable(model.problem));
        const QByteArray published = readFile(control.statePath()).toUtf8();
        const QJsonObject timer = model.parse(published).object();
        QCOMPARE(timer.value("phase").toString(), QString("focus"));
        QCOMPARE(timer.value("running").toBool(), true);
        QCOMPARE(timer.value("total").toInt(), 25 * 60);
        QCOMPARE(timer.value("cyclePosition").toInt(), 1);
        QCOMPARE(timer.value("cycleLength").toInt(), 4);
        QCOMPARE(qint64(timer.value("pid").toDouble()), QCoreApplication::applicationPid());
        QCOMPARE(timer.value("alarm").toBool(true), false);
        QCOMPARE(timer.value("quiet").toBool(false), true);

        // Pomo wrote the file ten minutes ago; the bar counts on from the end
        // time, so it needs no file a second.
        QCOMPARE(model.call("remaining", published, double(rig.now)).toInt(), 15 * 60);
        QCOMPARE(model.call("remaining", published, double(rig.now + 60500)).toInt(), 14 * 60);
        QCOMPARE(model.call("remaining", published, double(rig.now + 3600000)).toInt(), 0);
        QCOMPARE(model.call("progress", published, double(rig.now)).toDouble(), 0.4);
        QCOMPARE(model.call("progress", published, double(rig.now + 3600000)).toDouble(), 1.0);

        // Paused, the time left is the one Pomo wrote, whatever the clock says.
        control.handle("toggle");
        const QByteArray paused = readFile(control.statePath()).toUtf8();
        QCOMPARE(model.call("remaining", paused, double(rig.now + 3600000)).toInt(), 15 * 60);
        QCOMPARE(model.call("progress", paused, double(rig.now + 3600000)).toDouble(), 0.4);
    }

    void theBarLightsUpForAPhaseThatWaits()
    {
        Rig rig;
        QTemporaryDir runtime;
        Control control(rig.backend.get(), runtime.path());
        BarModel model;
        QVERIFY2(model.object, qPrintable(model.problem));
        auto published = [&] { return readFile(control.statePath()).toUtf8(); };

        QCOMPARE(model.call("waited", published(), double(rig.now)).toInt(), 0);
        control.handle("toggle");
        QCOMPARE(model.call("waited", published(), double(rig.now + 60000)).toInt(), 0);
        rig.pass(25 * 60000);
        // Waiting from the moment the phase ran out, and counting.
        QCOMPARE(model.call("waited", published(), double(rig.now)).toInt(), 1);
        QCOMPARE(model.call("waited", published(), double(rig.now + 192500)).toInt(), 192);
        control.handle("toggle");
        QCOMPARE(model.call("waited", published(), double(rig.now + 192500)).toInt(), 0);

        // The seconds turn when the window's do: 400 ms into a second of a
        // running phase, the next one is 400 ms away.
        QCOMPARE(model.call("untilNextSecond", published(), double(rig.now + 600)).toInt(), 410);
        // The clock set back shows no more time than the phase has.
        QCOMPARE(model.call("remaining", published(), double(rig.now - 3600000)).toInt(), 5 * 60);
    }

    void theCardShowsTheCurrentTask()
    {
        Rig rig;
        QTemporaryDir runtime;
        Control control(rig.backend.get(), runtime.path());
        BarModel model;
        QVERIFY2(model.object, qPrintable(model.problem));
        // What the card puts under the time, of the state Pomo has published.
        auto task = [&] { return model.parse(readFile(control.statePath()).toUtf8()).object().value("task"); };

        // No current task: an empty name, and the card leaves the line out.
        QCOMPARE(task().toString("none given"), QString());

        // Named, changed and cleared: each is in the state the card reads next.
        QVERIFY(control.handle("task Lecture 3: inverses"));
        QCOMPARE(task().toString(), QString("Lecture 3: inverses"));
        QVERIFY(control.handle("task Problem set 2"));
        QCOMPARE(task().toString(), QString("Problem set 2"));
        QVERIFY(control.handle("task"));
        QCOMPARE(task().toString("none given"), QString());
    }

    void theBarSaysWhenPomoAndItsWidgetDoNotBelongTogether()
    {
        BarModel model;
        QVERIFY2(model.object, qPrintable(model.problem));
        QVariant version;
        QMetaObject::invokeMethod(model.object.get(), "version", Q_RETURN_ARG(QVariant, version));
        QCOMPARE(version.toString(), QString(POMO_VERSION));

        auto staleness = [&](const QJsonObject &state) {
            return model.call("staleness", QString::fromUtf8(QJsonDocument(state).toJson())).toString();
        };
        QCOMPARE(staleness({{"version", POMO_VERSION}, {"outdated", false}}), QString());
        // Upgraded under a Pomo that is still open, or one from before it said.
        QCOMPARE(staleness({{"version", POMO_VERSION}, {"outdated", true}}), QString("outdated"));
        QCOMPARE(staleness({{"phase", "focus"}}), QString("outdated"));
        QCOMPARE(staleness({{"version", "<b>9</b>"}}), QString("outdated"));
        QCOMPARE(staleness({{"version", "99.0.0"}}), QString("mismatch"));
    }

    void theBarKeepsOnlyWhatItKnowsFromTheStateFile()
    {
        BarModel model;
        QVERIFY2(model.object, qPrintable(model.problem));

        // Not a timer at all.
        for (const QByteArray &junk : {QByteArray(""), QByteArray("{"), QByteArray("null"), QByteArray("42"),
                                       QByteArray("[1, 2]"), QByteArray("\"<img src=x>\"")})
            QVERIFY2(model.parse(junk).isNull(), junk.constData());

        // Markup, and numbers far out of range, where the timer should be.
        const QJsonObject sent{
            {"phase", "<img src=\"https://example.invalid/tracker\">"},
            {"running", "<b>yes</b>"},
            {"endsAt", "<i>soon</i>"},
            {"remaining", 1e12},
            {"total", -5},
            {"cyclePosition", "<b>3</b>"},
            {"cycleLength", 1000},
            {"pid", "$(reboot)"},
            {"alarm", "<u>on</u>"},
            {"quiet", 1},
            {"silenced", "true"},
            {"extra", "<script>alert(1)</script>"},
        };
        const QJsonObject odd = model.parse(QJsonDocument(sent).toJson()).object();
        QCOMPARE(odd.value("phase").toString(), QString("focus"));
        QCOMPARE(odd.value("running").toBool(true), false);
        QCOMPARE(odd.value("endsAt").toDouble(-1), 0.0);
        QCOMPARE(odd.value("remaining").toInt(), 86400);
        QCOMPARE(odd.value("total").toInt(-1), 0);
        QCOMPARE(odd.value("cyclePosition").toInt(), 1);
        QCOMPARE(odd.value("cycleLength").toInt(), 99);
        QCOMPARE(odd.value("pid").toInt(-1), 0);
        QVERIFY(odd.value("alarm").isNull());
        QVERIFY(odd.value("quiet").isNull());
        QVERIFY(!odd.contains("silenced"));
        QVERIFY(!odd.contains("extra"));
        // Every text that is kept is one of the widget's own words.
        for (auto it = odd.begin(); it != odd.end(); ++it)
            QVERIFY2(!it.value().toVariant().toString().contains('<'), qPrintable(it.key()));

        // Two texts are free, and kept as they came for the card to draw as
        // plain text. What went wrong is never more than a few lines.
        const QString markup = "<img src=\"https://example.invalid/tracker\"> is missing.";
        QJsonObject state{{"trouble", markup}};
        QCOMPARE(model.parse(QJsonDocument(state).toJson()).object().value("trouble").toString(), markup);
        state["trouble"] = QString(5000, QChar('x'));
        QCOMPARE(model.parse(QJsonDocument(state).toJson()).object().value("trouble").toString().size(), 300);
        state["trouble"] = QJsonObject{{"text", markup}};
        QCOMPARE(model.parse(QJsonDocument(state).toJson()).object().value("trouble").toString(), QString());

        // The current task's name is never longer than Pomo lets a name be.
        state = QJsonObject{{"task", markup}};
        QCOMPARE(model.parse(QJsonDocument(state).toJson()).object().value("task").toString(), markup);
        state["task"] = QString(5000, QChar('x'));
        QCOMPARE(model.parse(QJsonDocument(state).toJson()).object().value("task").toString().size(), 120);
        state["task"] = QJsonObject{{"name", markup}};
        QCOMPARE(model.parse(QJsonDocument(state).toJson()).object().value("task").toString("left out"), QString());
    }

    void theBarDrawsEveryTextAsPlainText()
    {
        // A Text left at its default would take markup in what it shows for
        // rich text and load whatever that markup names.
        const QStringList files = widgetFiles(".qml");
        QVERIFY(files.contains(":/widget/BarWidget.qml"));
        QVERIFY(files.contains(":/widget/Card.qml"));
        static const QRegularExpression text(R"((^|[^A-Za-z.])Text\s*\{)");
        for (const QString &file : files) {
            const QString source = readFile(file);
            QVERIFY2(!source.isEmpty(), qPrintable(file));
            int texts = 0;
            auto found = text.globalMatch(source);
            while (found.hasNext()) {
                found.next();
                ++texts;
            }
            QVERIFY2(texts == source.count("textFormat: Text.PlainText"), qPrintable(file));
        }
        QVERIFY(readFile(":/widget/Card.qml").count("textFormat: Text.PlainText") > 0);
    }

    void theCardFindsItsKeysOnAnyLayout()
    {
        BarModel model;
        QVERIFY2(model.object, qPrintable(model.problem));
        auto key = [&](const QString &typed, int scanCode) { return model.call("key", typed, scanCode).toString(); };

        QCOMPARE(key("s", 39), QString("s"));
        QCOMPARE(key("S", 39), QString("s"));
        QCOMPARE(key("+", 21), QString("+"));
        QCOMPARE(key("-", 20), QString("-"));
        // Dvorak types o where QWERTY has s; the letter typed is the one meant.
        QCOMPARE(key("o", 39), QString("o"));

        // Russian and Greek type no Latin letters, so the key's place decides.
        QCOMPARE(key(QString::fromUtf8("ы"), 39), QString("s"));
        QCOMPARE(key(QString::fromUtf8("К"), 27), QString("r"));
        QCOMPARE(key(QString::fromUtf8("щ"), 32), QString("o"));
        QCOMPARE(key(QString::fromUtf8("в"), 40), QString("d"));
        QCOMPARE(key(QString::fromUtf8("ь"), 58), QString("m"));
        QCOMPARE(key(QString::fromUtf8("σ"), 39), QString("s"));
        QCOMPARE(key(QString::fromUtf8("й"), 24), QString());

        // A German sharp s sits where QWERTY has its minus, and means neither.
        QCOMPARE(key(QString::fromUtf8("ß"), 20), QString());
        QCOMPARE(key("", 39), QString());
        QCOMPARE(key(" ", 65), QString());
        QCOMPARE(key("ab", 39), QString());
    }

    void theBarsCatalogsMatchItsStrings()
    {
        auto catalog = [](const QString &file) {
            return QJsonDocument::fromJson(readFile(file).toUtf8()).object();
        };
        auto placeholders = [](const QString &text) {
            static const QRegularExpression placeholder("%\\d");
            QStringList found;
            auto it = placeholder.globalMatch(text);
            while (it.hasNext())
                found << it.next().captured();
            found.sort();
            return found;
        };

        // English lists exactly the strings the widget asks for.
        QSet<QString> used;
        static const QRegularExpression key("\"((?:phase|tooltip|card)\\.[A-Za-z]+)\"");
        for (const QString &file : widgetFiles(".qml")) {
            auto it = key.globalMatch(readFile(file));
            while (it.hasNext())
                used << it.next().captured(1);
        }
        const QJsonObject english = catalog(":/widget/i18n/en.json");
        const QStringList keys = english.keys();
        QVERIFY(keys.size() > 10);
        QCOMPARE(QSet<QString>(keys.begin(), keys.end()), used);

        // And every other language translates each of them, placeholders and all.
        const QStringList catalogs = widgetFiles(".json").filter("/i18n/");
        QVERIFY(catalogs.size() >= 6);
        for (const QString &file : catalogs) {
            const QJsonObject strings = catalog(file);
            QVERIFY2(strings.keys() == keys, qPrintable(file));
            for (const QString &name : keys) {
                const QString where = file + " " + name;
                QVERIFY2(strings.value(name).isString() && !strings.value(name).toString().isEmpty(), qPrintable(where));
                QVERIFY2(placeholders(strings.value(name).toString()) == placeholders(english.value(name).toString()), qPrintable(where));
            }
        }
    }

    void theVersionIsTheSameEverywhere()
    {
        // CMakeLists.txt holds it; the bar widget and the recipe repeat it.
        const QString version = POMO_VERSION;
        QVERIFY(QRegularExpression("^\\d+\\.\\d+\\.\\d+$").match(version).hasMatch());
        const QJsonObject manifest = QJsonDocument::fromJson(readFile(":/widget/manifest.json").toUtf8()).object();
        QCOMPARE(manifest.value("version").toString(), version);
        const QString recipe = readFile(QFINDTESTDATA("../pkgbuild/PKGBUILD"));
        QVERIFY(recipe.contains("\npkgver=" + version + "\n"));
    }
};

QTEST_MAIN(WidgetTests)
#include "widget_tests.moc"
