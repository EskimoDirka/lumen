// lumen: settings for the MSI MPG 491CQP QD-OLED monitor on Linux.
// An unofficial, open-source companion; not made by or affiliated with MSI.

#include <QCoreApplication>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QUrl>

#include "cli.h"
#include "monitor.h"
#include "runner.h"
#include "theme.h"
#include "translator.h"

static constexpr auto Version = "0.1.0";

int main(int argc, char *argv[]) {
    QStringList args;
    for (int i = 0; i < argc; ++i)
        args << QString::fromLocal8Bit(argv[i]);

    // Everything but `lumen open` (or no command) runs without a display.
    if (Cli::handles(args)) {
        QCoreApplication app(argc, argv);
        app.setApplicationName("lumen");
        app.setApplicationVersion(Version);
        return Cli::run(args);
    }

    QGuiApplication app(argc, argv);
    app.setApplicationName("lumen");
    app.setApplicationVersion(Version);

    // Matches the window to lumen.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon.
    app.setDesktopFileName("lumen");
    app.setWindowIcon(QIcon::fromTheme("lumen"));

    QQuickStyle::setStyle("Material");

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    ProcessRunner runner;
    Monitor monitor(&runner);

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("monitor", &monitor);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    monitor.refresh();
    monitor.watchUsb();
    return app.exec();
}
