// keybinds — change Hyprland shortcuts and see conflicts before they bite.

#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>

#include "backend.h"
#include "inputcapture.h"
#include "theme.h"
#include "translator.h"

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    app.setApplicationName("keybinds");
    app.setApplicationVersion("0.1.0");

    // Matches the window to keybinds.desktop, so the compositor (Wayland
    // app_id) and the launcher pick up the installed icon.
    app.setDesktopFileName("keybinds");
    app.setWindowIcon(QIcon::fromTheme("keybinds"));

    QQuickStyle::setStyle("Material");

    // The language file is overridable for the screenshot and interaction
    // harnesses, which run offscreen with a made-up desktop.
    Translator translator(qEnvironmentVariable("KEYBINDS_LANGUAGE_FILE"));
    app.installTranslator(&translator);

    Theme theme(qEnvironmentVariable("KEYBINDS_THEME_DIR"));
    Backend backend;
    InputCapture inputCapture;

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    QObject::connect(&translator, &Translator::changed, &backend, &Backend::refresh);
    QObject::connect(&backend, &Backend::capturingChanged, &inputCapture, [&backend, &inputCapture] {
        if (backend.capturing())
            inputCapture.start();
        else
            inputCapture.stop();
    });

    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.rootContext()->setContextProperty("inputCapture", &inputCapture);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    return app.exec();
}
