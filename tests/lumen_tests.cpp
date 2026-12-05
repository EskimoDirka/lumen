#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QRegularExpression>
#include <QTimer>

#include "monitor.h"
#include "theme.h"
#include "translator.h"

// Plays back canned tool output and records what was run. Replies come from
// the event loop, as a real process's would.
class FakeRunner : public Runner {
public:
    QList<QStringList> calls;
    std::function<RunResult(const QString &, const QStringList &)> reply;

    void run(const QString &program, const QStringList &args, Done done) override {
        calls << (QStringList{program} + args);
        const RunResult result = reply(program, args);
        QTimer::singleShot(0, [done, result] { done(result); });
    }
};

static const char *MsigdStatus = R"(frequency : 144
pixel_shift : normal
static_screen_detection : on
multi_logo_detection : on
taskbar_detection : on
boundary_detection : on
protect_notice : auto
game_mode : premium_color
pro_mode : eco
color_preset : normal
input : dp
kvm : auto
auto_scan : on
serial : SHOULDNOTAPPEAR
)";

static const char *DdcStatus = "VCP 10 C 70 100\nVCP 12 C 65 100\n";

// A monitor that answers like the real one and remembers writes.
struct FakeMonitor {
    QMap<QString, QString> msigd{{"pixel_shift", "normal"}, {"taskbar_detection", "on"}};
    bool refuseWrites = false;

    RunResult operator()(const QString &program, const QStringList &args) {
        RunResult r;
        if (program == "ddcutil") {
            if (args.contains("setvcp"))
                return r;
            r.out = DdcStatus;
            return r;
        }
        if (args.value(0) == "--query") {
            QString out = MsigdStatus;
            for (auto it = msigd.begin(); it != msigd.end(); ++it)
                out.replace(QRegularExpression("^" + it.key() + " : .*$", QRegularExpression::MultilineOption),
                            it.key() + " : " + it.value());
            r.out = out;
            return r;
        }
        if (refuseWrites) {
            r.exitCode = 1;
            r.err = "msigd: Tests missing - write access disabled\n";
            return r;
        }
        msigd[args.value(0).mid(2)] = args.value(1);
        return r;
    }
};

class LumenTests : public QObject {
    Q_OBJECT

private slots:
    void parsesMsigd()
    {
        const QVariantMap v = Monitor::parseMsigd(MsigdStatus);
        QCOMPARE(v.value("pixel_shift").toString(), QString("normal"));
        QCOMPARE(v.value("game_mode").toString(), QString("premium_color"));
        QCOMPARE(v.value("frequency").toString(), QString("144"));
        // The panel's serial never leaves msigd's output.
        QVERIFY(!v.contains("serial"));
        QVERIFY(Monitor::parseMsigd("Unexpected id combination\nmsigd: No usb device found\n").isEmpty());
    }

    void parsesDdc()
    {
        const QVariantMap v = Monitor::parseDdc(DdcStatus);
        QCOMPARE(v.value("brightness").toString(), QString("70"));
        QCOMPARE(v.value("contrast").toString(), QString("65"));
    }

    void validates()
    {
        QVERIFY(Monitor::validate("pixel_shift", "fast").isEmpty());
        QVERIFY(!Monitor::validate("pixel_shift", "off").isEmpty());
        QVERIFY(!Monitor::validate("game_mode", "cinema").isEmpty());
        QVERIFY(!Monitor::validate("nonsense", "1").isEmpty());
        QVERIFY(Monitor::validate("brightness", "0").isEmpty());
        QVERIFY(!Monitor::validate("brightness", "101").isEmpty());
        QVERIFY(!Monitor::validate("brightness", "bright").isEmpty());
    }

    void refreshReadsBothTools()
    {
        FakeRunner runner;
        FakeMonitor fake;
        runner.reply = std::ref(fake);
        Monitor monitor(&runner, nullptr, "/nonexistent", "msigd", "ddcutil", "");
        QSignalSpy idle(&monitor, &Monitor::idle);
        monitor.refresh();
        QVERIFY(idle.wait());
        QCOMPARE(monitor.state(), QString("online"));
        QVERIFY(monitor.pictureAvailable());
        QCOMPARE(monitor.value("taskbar_detection"), QString("on"));
        QCOMPARE(monitor.value("brightness"), QString("70"));
        QCOMPARE(runner.calls.size(), 2);
        QCOMPARE(runner.calls[1].mid(0, 3), (QStringList{"ddcutil", "--model", Monitor::DdcModel}));
    }

    void reportsWhyItCantConnect()
    {
        QTemporaryDir sysfs;
        FakeRunner runner;
        Monitor monitor(&runner, nullptr, sysfs.path(), "msigd", "ddcutil", "");
        QSignalSpy idle(&monitor, &Monitor::idle);

        runner.reply = [](const QString &, const QStringList &) { RunResult r; r.started = false; r.exitCode = -1; return r; };
        monitor.refresh();
        QVERIFY(idle.wait());
        QCOMPARE(monitor.state(), QString("missing"));
        QVERIFY(!monitor.pictureAvailable());

        runner.reply = [](const QString &, const QStringList &) {
            RunResult r; r.exitCode = 1; r.err = "msigd: No usb device found\n"; return r;
        };
        monitor.refresh();
        QVERIFY(idle.wait());
        QCOMPARE(monitor.state(), QString("unplugged"));

        // What msigd actually prints with the monitor's USB cable pulled out.
        runner.reply = [](const QString &, const QStringList &) {
            RunResult r; r.exitCode = 1; r.err = "msigd: No msigd target monitors found\n\nTry 'msigd --help'\n"; return r;
        };
        monitor.refresh();
        QVERIFY(idle.wait(5000));
        QCOMPARE(monitor.state(), QString("unplugged"));

        // The device is on the bus, so msigd failing to open it is permissions.
        QDir(sysfs.path()).mkpath("5-1.3");
        write(sysfs.filePath("5-1.3/idVendor"), "1462\n");
        write(sysfs.filePath("5-1.3/idProduct"), "3fa4\n");
        monitor.refresh();
        QVERIFY(idle.wait());
        QCOMPARE(monitor.state(), QString("permission"));
    }

    void reconnectsWhenTheCableComesBack()
    {
        QTemporaryDir sysfs;
        FakeRunner runner;
        FakeMonitor fake;
        bool plugged = false;
        runner.reply = [&](const QString &program, const QStringList &args) {
            if (program == "msigd" && !plugged) {
                RunResult r; r.exitCode = 1; r.err = "msigd: No msigd target monitors found\n"; return r;
            }
            return fake(program, args);
        };
        Monitor monitor(&runner, nullptr, sysfs.path(), "msigd", "ddcutil", "");
        QSignalSpy idle(&monitor, &Monitor::idle);
        monitor.refresh();
        QVERIFY(idle.wait());
        QCOMPARE(monitor.state(), QString("unplugged"));
        monitor.watchUsb(50);

        // The cable goes in: the device shows up in sysfs and msigd answers.
        plugged = true;
        QDir(sysfs.path()).mkpath("5-1.3");
        write(sysfs.filePath("5-1.3/idVendor"), "1462\n");
        write(sysfs.filePath("5-1.3/idProduct"), "3fa4\n");
        QTRY_COMPARE_WITH_TIMEOUT(monitor.state(), QString("online"), 5000);

        // And out again.
        QDir(sysfs.filePath("5-1.3")).removeRecursively();
        QTRY_COMPARE_WITH_TIMEOUT(monitor.state(), QString("unplugged"), 2000);
    }

    void writesThroughMsigdAndReadsBack()
    {
        FakeRunner runner;
        FakeMonitor fake;
        runner.reply = std::ref(fake);
        Monitor monitor(&runner, nullptr, "/nonexistent", "msigd", "ddcutil", "");
        QSignalSpy idle(&monitor, &Monitor::idle);
        monitor.refresh();
        QVERIFY(idle.wait());

        runner.calls.clear();
        monitor.set("pixel_shift", "fast");
        QCOMPARE(monitor.value("pixel_shift"), QString("fast"));   // shown at once
        QVERIFY(idle.wait(5000));
        QCOMPARE(runner.calls[0], (QStringList{"msigd", "--pixel_shift", "fast"}));
        QCOMPARE(runner.calls[1], (QStringList{"msigd", "--query", "--filter", "pixel_shift"}));
        QCOMPARE(fake.msigd["pixel_shift"], QString("fast"));
        QCOMPARE(monitor.value("pixel_shift"), QString("fast"));
    }

    void refusedWriteIsPutBack()
    {
        FakeRunner runner;
        FakeMonitor fake;
        runner.reply = std::ref(fake);
        Monitor monitor(&runner, nullptr, "/nonexistent", "msigd", "ddcutil", "");
        QSignalSpy idle(&monitor, &Monitor::idle);
        monitor.refresh();
        QVERIFY(idle.wait());

        fake.refuseWrites = true;
        QSignalSpy failed(&monitor, &Monitor::failed);
        monitor.set("taskbar_detection", "off");
        QVERIFY(idle.wait());
        QCOMPARE(failed.size(), 1);
        QCOMPARE(monitor.value("taskbar_detection"), QString("on"));
    }

    void readOnlySettingsAreNeverSent()
    {
        FakeRunner runner;
        FakeMonitor fake;
        runner.reply = std::ref(fake);
        Monitor monitor(&runner, nullptr, "/nonexistent", "msigd", "ddcutil", "");
        QSignalSpy failed(&monitor, &Monitor::failed);
        monitor.set("pro_mode", "srgb");
        monitor.set("pixel_shift", "off");
        QCOMPARE(failed.size(), 2);
        QVERIFY(runner.calls.isEmpty());
    }

    void colourTemperatureAndGameModeGoOverUsb()
    {
        FakeRunner runner;
        FakeMonitor fake;
        runner.reply = std::ref(fake);
        Monitor monitor(&runner, nullptr, "/nonexistent", "msigd", "ddcutil", "");
        QSignalSpy idle(&monitor, &Monitor::idle);
        monitor.refresh();
        QVERIFY(idle.wait());
        QCOMPARE(monitor.value("color_preset"), QString("normal"));

        runner.calls.clear();
        monitor.set("color_preset", "warm");
        QVERIFY(idle.wait(5000));
        QCOMPARE(runner.calls[0], (QStringList{"msigd", "--color_preset", "warm"}));
        QVERIFY(!Monitor::validate("color_preset", "6500k").isEmpty());
        QVERIFY(Monitor::validate("game_mode", "fps").isEmpty());
        QVERIFY(Monitor::validate("input", "usbc").isEmpty());
        QVERIFY(Monitor::validate("kvm", "upstream").isEmpty());
        // Handing the USB to the USB-C device would cut lumen off.
        QVERIFY(!Monitor::validate("kvm", "type_c").isEmpty());
        QVERIFY(Monitor::validate("auto_scan", "off").isEmpty());
        QVERIFY(!Monitor::validate("auto_scan", "auto").isEmpty());
    }

    void undoAndRedo()
    {
        FakeRunner runner;
        FakeMonitor fake;
        runner.reply = std::ref(fake);
        Monitor monitor(&runner, nullptr, "/nonexistent", "msigd", "ddcutil", "");
        QSignalSpy idle(&monitor, &Monitor::idle);
        monitor.refresh();
        QVERIFY(idle.wait());

        monitor.set("taskbar_detection", "off");
        QVERIFY(idle.wait(5000));
        QVERIFY(monitor.canUndo());
        monitor.undo();
        QVERIFY(idle.wait(5000));
        QCOMPARE(fake.msigd["taskbar_detection"], QString("on"));
        QVERIFY(monitor.canRedo());
        monitor.redo();
        QVERIFY(idle.wait(5000));
        QCOMPARE(fake.msigd["taskbar_detection"], QString("off"));
    }

    void msigdRunsUnderTheSharedLock()
    {
        FakeRunner runner;
        FakeMonitor fake;
        runner.reply = std::ref(fake);
        Monitor monitor(&runner, nullptr, "/nonexistent", "msigd", "ddcutil", "/run/x/lumen-msigd.lock");
        QSignalSpy idle(&monitor, &Monitor::idle);
        monitor.refresh();
        QVERIFY(idle.wait());
        QCOMPARE(runner.calls[0].mid(0, 5), (QStringList{"flock", "-w", "10", "/run/x/lumen-msigd.lock", "msigd"}));
        // ddcutil uses the display cable, so it doesn't need the lock.
        QCOMPARE(runner.calls[1].value(0), QString("ddcutil"));

        // flock reports a missing msigd itself.
        runner.reply = [](const QString &, const QStringList &) {
            RunResult r; r.exitCode = 1; r.err = "flock: failed to execute msigd: No such file or directory\n"; return r;
        };
        monitor.refresh();
        QVERIFY(idle.wait());
        QCOMPARE(monitor.state(), QString("missing"));
    }

    void aFailedReadIsTriedOnceMore()
    {
        FakeRunner runner;
        FakeMonitor fake;
        int failures = 1;
        runner.reply = [&](const QString &program, const QStringList &args) {
            if (program == "msigd" && failures-- > 0) {
                RunResult r; r.exitCode = 2; r.err = "msigd: Error on device identification\n"; return r;
            }
            return fake(program, args);
        };
        Monitor monitor(&runner, nullptr, "/nonexistent", "msigd", "ddcutil", "");
        QSignalSpy idle(&monitor, &Monitor::idle);
        QSignalSpy failed(&monitor, &Monitor::failed);
        monitor.refresh();
        QVERIFY(idle.wait(5000));
        QCOMPARE(monitor.state(), QString("online"));
        QCOMPARE(failed.size(), 0);
        // The retry ran before ddcutil, not after it.
        QCOMPARE(runner.calls[1].value(0), QString("msigd"));
        QCOMPARE(runner.calls[2].value(0), QString("ddcutil"));
    }

    void themeFallsBack()
    {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#FFD60A"));
    }

    void themeReadsAccent()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("theme");
        write(dir.path() + "/theme/colors.toml", "accent = \"#112233\"\n");
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#112233"));
    }

    void translatorFollowsTheLanguageFile()
    {
        QTemporaryDir dir;
        write(dir.path() + "/language", "pt-BR\n");
        write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})");
        write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})");
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
    }

private:
    static void write(const QString &path, const QByteArray &contents)
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(contents);
    }
};

QTEST_MAIN(LumenTests)
#include "lumen_tests.moc"
