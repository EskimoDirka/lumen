#include "monitor.h"

#include <QDir>
#include <QFile>
#include <QRegularExpression>

namespace {

// DDC/CI colour presets (VCP 0x14) the monitor lists, by lumen's name.
const QList<QPair<QString, int>> &colorPresets() {
    static const QList<QPair<QString, int>> presets = {
        {"srgb", 0x01}, {"5000k", 0x04}, {"6500k", 0x05}, {"7500k", 0x06},
        {"8200k", 0x07}, {"9300k", 0x08}, {"11500k", 0x0a}, {"user", 0x0b},
    };
    return presets;
}

QStringList presetNames() {
    QStringList names;
    for (const auto &p : colorPresets())
        names << p.first;
    return names;
}

const QHash<QString, QString> &ddcCodes() {
    static const QHash<QString, QString> codes = {
        {"brightness", "10"}, {"contrast", "12"}, {"color_preset", "14"},
    };
    return codes;
}

} // namespace

const QList<Monitor::Setting> &Monitor::settings() {
    // The writable msigd settings are exactly the ones msigd's
    // write_verified() lets through for the 491CQP; msigd refuses the rest.
    static const QList<Setting> list = {
        {"pixel_shift", {"slow", "normal", "fast"}, true, false},
        {"static_screen_detection", {"off", "on"}, true, false},
        {"multi_logo_detection", {"off", "on"}, true, false},
        {"taskbar_detection", {"off", "on"}, true, false},
        {"boundary_detection", {"off", "on"}, true, false},
        {"protect_notice", {"auto", "usage_24h"}, true, false},
        {"game_mode", {}, false, false},
        {"pro_mode", {}, false, false},
        {"input", {}, false, false},
        {"kvm", {}, false, false},
        {"frequency", {}, false, false},
        {"brightness", {}, true, true},
        {"contrast", {}, true, true},
        // Read-only: on the 491CQP, colour preset writes over DDC/CI don't
        // round-trip (5000K reads back as 7500K, sRGB as 0x4d); only 6500K
        // does. The OSD's colour temperature is likely msigd's color_preset.
        {"color_preset", presetNames(), false, true},
    };
    return list;
}

const Monitor::Setting *Monitor::find(const QString &key) {
    for (const auto &s : settings())
        if (s.key == key)
            return &s;
    return nullptr;
}

QString Monitor::validate(const QString &key, const QString &value) {
    const Setting *s = find(key);
    if (!s)
        return tr("Unknown setting: %1").arg(key);
    if (!s->writable)
        return tr("%1 can be read but not changed yet").arg(key);
    if (!s->choices.isEmpty()) {
        if (!s->choices.contains(value))
            return tr("%1 takes one of: %2").arg(key, s->choices.join(", "));
        return {};
    }
    bool ok = false;
    const int n = value.toInt(&ok);
    if (!ok || n < 0 || n > 100)
        return tr("%1 takes a number from 0 to 100").arg(key);
    return {};
}

QVariantMap Monitor::parseMsigd(const QString &out) {
    QVariantMap values;
    static const QRegularExpression line(R"(^(\w+) : (.*)$)");
    for (const QString &raw : out.split('\n')) {
        const auto m = line.match(raw.trimmed());
        if (m.hasMatch() && find(m.captured(1)) && m.captured(1) != "serial")
            values.insert(m.captured(1), m.captured(2).trimmed());
    }
    return values;
}

QVariantMap Monitor::parseDdc(const QString &out) {
    QVariantMap values;
    // "VCP 10 C 70 100" for a continuous value, "VCP 14 SNC x05" for a list.
    static const QRegularExpression cont(R"(^VCP ([0-9A-Fa-f]{2}) C (\d+) \d+)");
    static const QRegularExpression snc(R"(^VCP ([0-9A-Fa-f]{2}) SNC x([0-9A-Fa-f]{2}))");
    for (const QString &raw : out.split('\n')) {
        const QString l = raw.trimmed();
        auto m = cont.match(l);
        if (m.hasMatch()) {
            const QString code = m.captured(1).toUpper();
            if (code == "10") values.insert("brightness", m.captured(2));
            if (code == "12") values.insert("contrast", m.captured(2));
            continue;
        }
        m = snc.match(l);
        if (m.hasMatch() && m.captured(1) == "14") {
            const int v = m.captured(2).toInt(nullptr, 16);
            for (const auto &p : colorPresets())
                if (p.second == v)
                    values.insert("color_preset", p.first);
        }
    }
    return values;
}

QString Monitor::defaultLockPath() {
    QString dir = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (dir.isEmpty())
        dir = QDir::tempPath();
    return dir + "/lumen-msigd.lock";
}

Monitor::Monitor(Runner *runner, QObject *parent, const QString &sysfsUsb, const QString &msigd,
                 const QString &ddcutil, const QString &lockPath)
    : QObject(parent), m_runner(runner), m_sysfsUsb(sysfsUsb), m_msigd(msigd), m_ddcutil(ddcutil),
      m_lockPath(lockPath) {
    m_reread.setSingleShot(true);
    m_reread.setInterval(1500);
    connect(&m_reread, &QTimer::timeout, this, [this] {
        const QStringList keys = m_rereadKeys;
        m_rereadKeys.clear();
        readMsigd(keys);
        emit busyChanged();
    });
}

void Monitor::watchUsb(int intervalMs) {
    m_usbWasPresent = usbPresent();
    m_usbWatch.setInterval(intervalMs);
    connect(&m_usbWatch, &QTimer::timeout, this, [this] {
        const bool present = usbPresent();
        if (present == m_usbWasPresent)
            return;
        m_usbWasPresent = present;
        if (present) {
            // udev applies the access rule just after the device appears, so
            // give it a moment before msigd tries to open it.
            QTimer::singleShot(1000, this, &Monitor::refresh);
        } else if (m_state == "online" || m_state == "error") {
            setState("unplugged");
        }
    });
    m_usbWatch.start();
}

bool Monitor::usbPresent() const {
    const QDir dir(m_sysfsUsb);
    for (const QString &entry : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        auto read = [&](const char *name) {
            QFile f(dir.filePath(entry + "/" + name));
            return f.open(QIODevice::ReadOnly) ? QString::fromLatin1(f.readAll()).trimmed() : QString();
        };
        if (read("idVendor") == UsbVendor && read("idProduct") == UsbProduct)
            return true;
    }
    return false;
}

void Monitor::setState(const QString &state) {
    if (state == m_state)
        return;
    m_state = state;
    emit stateChanged();
}

QString Monitor::classify(const RunResult &result) const {
    // flock reports a missing msigd as "flock: failed to execute msigd".
    if (!result.started || result.err.contains("failed to execute"))
        return "missing";
    if (result.exitCode == 0)
        return "online";
    // msigd says "No msigd target monitors found" when the monitor's USB
    // device is gone (cable out), and "No usb device found" when it's there
    // but can't be opened. sysfs settles which, whatever the wording.
    const QString said = result.err + result.out;
    if (said.contains("No msigd target monitors found") || said.contains("No usb device found"))
        return usbPresent() ? "permission" : "unplugged";
    return "error";
}

void Monitor::enqueue(Job job) {
    m_queue.append(std::move(job));
    emit busyChanged();
    if (!m_running)
        next();
}

void Monitor::next() {
    if (m_queue.isEmpty()) {
        m_running = false;
        emit busyChanged();
        if (!busy())
            emit idle();
        return;
    }
    m_running = true;
    const Job job = m_queue.takeFirst();
    auto start = [this, job] {
        m_runner->run(job.program, job.args, [this, job](const RunResult &result) {
            job.done(result);
            next();
        });
    };
    if (job.delayMs > 0)
        QTimer::singleShot(job.delayMs, this, start);
    else
        start();
}

Monitor::Job Monitor::msigdJob(const QStringList &args, std::function<void(const RunResult &)> done) const {
    if (m_lockPath.isEmpty())
        return {m_msigd, args, std::move(done)};
    // Wait up to 10 s for another lumen (the bar widget, the window) to finish.
    return {"flock", QStringList{"-w", "10", m_lockPath, m_msigd} + args, std::move(done)};
}

Monitor::Job Monitor::readJob(const QStringList &keys, bool retry) {
    return msigdJob({"--query", "--filter", keys.join(',')}, [this, keys, retry](const RunResult &result) {
        const QString state = classify(result);
        // One more go after a moment, ahead of anything else queued:
        // something outside lumen (msigd run by hand) may have had the monitor.
        if (state == "error" && retry) {
            Job again = readJob(keys, false);
            again.delayMs = 800;
            m_queue.prepend(again);
            return;
        }
        setState(state);
        if (state == "online") {
            const QVariantMap read = parseMsigd(result.out);
            for (auto it = read.begin(); it != read.end(); ++it)
                m_values.insert(it.key(), it.value());
            emit valuesChanged();
        } else if (state == "error") {
            emit failed(result.err.trimmed().split('\n').value(0));
        }
    });
}

void Monitor::readMsigd(const QStringList &keys) {
    enqueue(readJob(keys, true));
}

void Monitor::readDdc() {
    enqueue({m_ddcutil, {"--model", DdcModel, "--terse", "getvcp", "10", "12", "14"}, [this](const RunResult &result) {
                 const QVariantMap read = result.exitCode == 0 ? parseDdc(result.out) : QVariantMap();
                 const bool available = !read.isEmpty();
                 if (available != m_pictureAvailable) {
                     m_pictureAvailable = available;
                     emit stateChanged();
                 }
                 for (auto it = read.begin(); it != read.end(); ++it)
                     m_values.insert(it.key(), it.value());
                 if (available)
                     emit valuesChanged();
             }});
}

void Monitor::refresh() {
    QStringList keys;
    for (const auto &s : settings())
        if (!s.ddc)
            keys << s.key;
    readMsigd(keys);
    readDdc();
}

void Monitor::set(const QString &key, const QString &value) {
    if (const QString why = validate(key, value); !why.isEmpty()) {
        emit failed(why);
        return;
    }
    apply(key, value, true);
}

void Monitor::apply(const QString &key, const QString &value, bool record) {
    const QString before = this->value(key);
    if (before == value)
        return;
    if (record) {
        m_undo.append({key, before, value});
        m_redo.clear();
        emit historyChanged();
    }
    // Shown at once; put back if the monitor refuses.
    m_values.insert(key, value);
    emit valuesChanged();

    auto refused = [this, key, before](const RunResult &result) {
        m_values.insert(key, before);
        emit valuesChanged();
        const QString detail = result.err.trimmed().split('\n').value(0);
        emit failed(detail.isEmpty() ? tr("The monitor didn't take the change to %1").arg(key) : detail);
    };

    if (find(key)->ddc) {
        QString raw = value;
        if (key == "color_preset")
            for (const auto &p : colorPresets())
                if (p.first == value)
                    raw = "0x" + QString::number(p.second, 16);
        enqueue({m_ddcutil, {"--model", DdcModel, "setvcp", ddcCodes().value(key), raw},
                 [refused](const RunResult &result) {
                     if (result.exitCode != 0)
                         refused(result);
                 }});
        readDdc();
        return;
    }
    enqueue(msigdJob({"--" + key, value}, [this, key, refused](const RunResult &result) {
                 if (result.exitCode != 0) {
                     refused(result);
                     return;
                 }
                 if (!m_rereadKeys.contains(key))
                     m_rereadKeys << key;
                 m_reread.start();
             }));
}

void Monitor::undo() {
    if (m_undo.isEmpty())
        return;
    const Change c = m_undo.takeLast();
    m_redo.append(c);
    emit historyChanged();
    apply(c.key, c.from, false);
}

void Monitor::redo() {
    if (m_redo.isEmpty())
        return;
    const Change c = m_redo.takeLast();
    m_undo.append(c);
    emit historyChanged();
    apply(c.key, c.to, false);
}
