#include "pomo.h"

#include <QCoreApplication>
#include <QQmlContext>
#include <QQuickWindow>
#include <QUrl>

Pomo::InstalledTranslator::InstalledTranslator(const QString &languageFile) : Translator(languageFile) {
    QCoreApplication::installTranslator(this);
}

Pomo::Pomo(Backend *backend, std::unique_ptr<QLockFile> lock, const Desktop &desktop)
    : translator(desktop.languageFile),
      theme(desktop.themeDirectory),
      control(backend, std::move(lock), desktop.runtimeDirectory),
      alarm(backend, desktop.alarmPlayer),
      quiet(backend, desktop.quietShell),
      hooks(desktop.hooks ? std::make_unique<Hooks>(backend) : nullptr),
      tasks(backend),
      stats(backend),
      github(backend, desktop.gh) {
    control.setShell(desktop.controlShell);
    control.attach(&alarm, &quiet);
    if (desktop.offline)
        github.stayOffline();

    // Every qsTr() binding is re-evaluated when the Omarchy language changes.
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    // The phase name comes from C++, so nudge it to re-read on a switch.
    QObject::connect(&translator, &Translator::changed, backend, &Backend::stateChanged);
    QObject::connect(&translator, &Translator::changed, backend, &Backend::errorChanged);
    QObject::connect(&translator, &Translator::changed, &alarm, &Alarm::changed);
    QObject::connect(&translator, &Translator::changed, &quiet, &Quiet::changed);
    QObject::connect(&translator, &Translator::changed, &github, &GitHub::errorChanged);
    // The names Main.qml reads the parts by.
    QQmlContext *names = engine.rootContext();
    names->setContextProperty("translator", &translator);
    names->setContextProperty("theme", &theme);
    names->setContextProperty("backend", backend);
    names->setContextProperty("tasks", &tasks);
    names->setContextProperty("stats", &stats);
    names->setContextProperty("alarm", &alarm);
    names->setContextProperty("quiet", &quiet);
    names->setContextProperty("control", &control);
    names->setContextProperty("github", &github);
}

QQuickWindow *Pomo::load(bool hidden) {
    if (hidden)
        engine.setInitialProperties({{"visible", false}});
    engine.load(QUrl("qrc:/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    if (!window)
        return nullptr;
    QObject::connect(&control, &Control::showRequested, window, [window] {
        window->show();
        window->raise();
        window->requestActivate();
    });
    return window;
}
