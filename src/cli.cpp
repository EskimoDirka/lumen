#include "cli.h"

#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QTextStream>
#include <QTimer>

#include "monitor.h"

namespace {

QTextStream out(stdout), err(stderr);

const char *Usage = R"(lumen: settings for the MSI MPG 491CQP QD-OLED monitor.

  lumen open                          open the window (also with no command)
  lumen status [--json]               show every setting lumen knows
  lumen set <setting> <value> [--json]

Settings lumen can change:
  pixel_shift                slow, normal, fast
  static_screen_detection    off, on
  multi_logo_detection       off, on
  taskbar_detection          off, on
  boundary_detection         off, on
  protect_notice             auto, usage_24h
  brightness, contrast       0-100
  game_mode                  user, fps, racing, rts, rpg, premium_color
  color_preset               cool, normal, warm, custom (colour temperature)
  input                      hdmi1, hdmi2, dp, usbc
  kvm                        auto, upstream
  auto_scan                  off, on

With kvm on auto, switching input hands the monitor's USB to the device on
that input, so lumen can't switch back. pro_mode and frequency are read-only.

  lumen skill install                 install the agent skill

Exit status is 0 on success, 1 on error.
)";

// Runs the event loop until the monitor's queue is empty.
void settle(Monitor &monitor) {
    if (!monitor.busy())
        return;
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    QObject::connect(&monitor, &Monitor::idle, &loop, &QEventLoop::quit);
    timeout.start(30000);
    loop.exec();
}

QString explain(const Monitor &monitor) {
    const QString state = monitor.state();
    if (state == "missing")
        return "msigd isn't installed. lumen needs the msigd fork with MPG 491CQP support.";
    if (state == "unplugged")
        return "The monitor's USB control channel isn't connected. Plug the monitor's USB upstream cable into this PC.";
    if (state == "permission")
        return "The monitor is connected but msigd can't open it. Install the msigd package's udev rule, then replug the USB cable.";
    if (state == "error")
        return "msigd couldn't read the monitor.";
    return {};
}

QJsonObject statusJson(const Monitor &monitor) {
    QJsonObject values;
    const QVariantMap map = monitor.values();
    for (auto it = map.begin(); it != map.end(); ++it) {
        bool isNumber = false;
        const int n = it.value().toString().toInt(&isNumber);
        values.insert(it.key(), isNumber ? QJsonValue(n) : QJsonValue(it.value().toString()));
    }
    QJsonArray writable;
    for (const auto &s : Monitor::settings())
        if (s.writable)
            writable.append(s.key);
    QJsonObject o{{"ok", monitor.state() == "online"},
                  {"state", monitor.state()},
                  {"picture", monitor.pictureAvailable()},
                  {"values", values},
                  {"writable", writable}};
    if (const QString why = explain(monitor); !why.isEmpty())
        o.insert("error", why);
    return o;
}

int status(const QStringList &args) {
    ProcessRunner runner;
    Monitor monitor(&runner);
    monitor.refresh();
    settle(monitor);
    const bool ok = monitor.state() == "online";
    if (args.contains("--json")) {
        out << QJsonDocument(statusJson(monitor)).toJson(QJsonDocument::Indented);
    } else if (ok) {
        for (const auto &s : Monitor::settings())
            if (monitor.values().contains(s.key))
                out << s.key.leftJustified(26) << monitor.value(s.key) << (s.writable ? "" : "  (read-only)") << "\n";
        if (!monitor.pictureAvailable())
            out << "\nBrightness, contrast and colour preset need ddcutil and DDC/CI on the monitor.\n";
    }
    if (!ok) {
        err << explain(monitor) << "\n";
        return 1;
    }
    return 0;
}

int set(const QStringList &args) {
    QStringList rest = args.mid(2);
    const bool json = rest.removeAll("--json") > 0;
    if (rest.size() != 2) {
        err << "Usage: lumen set <setting> <value>\n";
        return 1;
    }
    const QString key = rest[0], value = rest[1];
    if (const QString why = Monitor::validate(key, value); !why.isEmpty()) {
        err << why << "\n";
        return 1;
    }

    ProcessRunner runner;
    Monitor monitor(&runner);
    QString failure;
    QObject::connect(&monitor, &Monitor::failed, [&](const QString &m) { failure = m; });
    monitor.refresh();
    settle(monitor);
    const bool ddc = Monitor::find(key)->ddc;
    if (ddc ? !monitor.pictureAvailable() : monitor.state() != "online") {
        err << (ddc ? QString("The monitor doesn't answer over DDC/CI (ddcutil).") : explain(monitor)) << "\n";
        return 1;
    }
    monitor.set(key, value);
    settle(monitor);

    // Confirmed only when reading it back gives the new value.
    const bool ok = failure.isEmpty() && monitor.value(key) == value;
    if (json)
        out << QJsonDocument(statusJson(monitor)).toJson(QJsonDocument::Indented);
    else if (ok)
        out << key << " " << value << "\n";
    if (!ok) {
        err << (failure.isEmpty() ? QString("The monitor reports %1 as %2").arg(key, monitor.value(key)) : failure)
            << "\n";
        return 1;
    }
    return 0;
}

int skillInstall() {
    QFile source(":/skill/SKILL.md");
    if (!source.open(QIODevice::ReadOnly)) {
        err << "The bundled skill is missing from this build.\n";
        return 1;
    }
    const QString path = QDir::homePath() + "/.claude/skills/lumen/SKILL.md";
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile target(path);
    if (!target.open(QIODevice::WriteOnly) || target.write(source.readAll()) < 0 || !target.commit()) {
        err << "Couldn't write " << path << "\n";
        return 1;
    }
    out << "Installed " << path << "\n";
    return 0;
}

} // namespace

namespace Cli {

bool handles(const QStringList &args) {
    const QString command = args.value(1);
    return !command.isEmpty() && command != "open";
}

int run(const QStringList &args) {
    const QString command = args.value(1);
    if (command == "status")
        return status(args);
    if (command == "set")
        return set(args);
    if (command == "skill" && args.value(2) == "install")
        return skillInstall();
    if (command == "help" || command == "--help" || command == "-h") {
        out << Usage;
        return 0;
    }
    err << "Unknown command: " << command << "\n\n" << Usage;
    return 1;
}

} // namespace Cli
