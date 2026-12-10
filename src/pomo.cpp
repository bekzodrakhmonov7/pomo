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
      theme(desktop.themeDirectory, desktop.hyprctl, desktop.hyprlandEvents),
      control(backend, std::move(lock), desktop.runtimeDirectory),
      alarm(backend, desktop.alarmPlayer, desktop.alarmDisplay),
      quiet(backend, desktop.quietShell),
      hooks(backend, desktop.hookRunner, desktop.hooksDirectory),
      tasks(backend),
      stats(backend),
      github(backend, desktop.gh) {
    control.setShell(desktop.controlShell);
    control.attach(&alarm, &quiet);
    if (desktop.githubOffline)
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
    QQmlContext *context = engine.rootContext();
    context->setContextProperty("translator", &translator);
    context->setContextProperty("theme", &theme);
    context->setContextProperty("backend", backend);
    context->setContextProperty("tasks", &tasks);
    context->setContextProperty("stats", &stats);
    context->setContextProperty("alarm", &alarm);
    context->setContextProperty("quiet", &quiet);
    context->setContextProperty("control", &control);
    context->setContextProperty("github", &github);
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
