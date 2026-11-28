#pragma once

#include <QList>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>

#include "runner.h"

// The MSI MPG 491CQP's settings, read and changed through two tools:
//  - msigd (our fork) over the monitor's USB control channel, for OLED Care
//    and the gaming status;
//  - ddcutil over DDC/CI on the display cable, for brightness, contrast and
//    the colour preset.
// Every value is kept as the string the tool uses ("on", "fast", "70"), in
// one map QML binds to. Commands run one at a time, so the two tools never
// talk to the monitor at once.
class Monitor : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    Q_PROPERTY(bool pictureAvailable READ pictureAvailable NOTIFY stateChanged)
    Q_PROPERTY(QVariantMap values READ values NOTIFY valuesChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY historyChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY historyChanged)

public:
    struct Setting {
        QString key;           // msigd's option name, or lumen's for DDC ones
        QStringList choices;   // empty for a number
        bool writable = false; // verified on the 491CQP (msigd's write_verified)
        bool ddc = false;
    };

    // The model name ddcutil matches on, and msigd's USB ids.
    static constexpr auto DdcModel = "MPG 491C OLED";
    static constexpr auto UsbVendor = "1462";
    static constexpr auto UsbProduct = "3fa4";

    explicit Monitor(Runner *runner, QObject *parent = nullptr, const QString &sysfsUsb = "/sys/bus/usb/devices",
                     const QString &msigd = "msigd", const QString &ddcutil = "ddcutil",
                     const QString &lockPath = defaultLockPath());

    // msigd fails ("Error on device identification") when two copies talk to
    // the monitor at once, as the window and the bar widget would. Every
    // msigd run holds this lock through flock(1); empty runs msigd bare.
    static QString defaultLockPath();

    // "loading", "online", "unplugged" (no USB control channel), "permission"
    // (the channel is there but the udev rule isn't), "missing" (no msigd),
    // or "error".
    QString state() const { return m_state; }
    bool pictureAvailable() const { return m_pictureAvailable; }
    QVariantMap values() const { return m_values; }
    QString value(const QString &key) const { return m_values.value(key).toString(); }
    bool busy() const { return !m_queue.isEmpty() || m_running || m_reread.isActive(); }
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }

    static const QList<Setting> &settings();
    static const Setting *find(const QString &key);
    // An empty string when value suits key, otherwise why it doesn't.
    static QString validate(const QString &key, const QString &value);
    // msigd's "name : value" lines, and ddcutil's --terse "VCP 10 C 70 100".
    static QVariantMap parseMsigd(const QString &out);
    static QVariantMap parseDdc(const QString &out);
    bool usbPresent() const;

    // Watch sysfs for the monitor's USB device while the window is open:
    // read the monitor once it appears, and say so when it goes. The CLI
    // doesn't call this; it reads once and exits.
    void watchUsb(int intervalMs = 2000);

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void set(const QString &key, const QString &value);
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();

signals:
    void stateChanged();
    void valuesChanged();
    void busyChanged();
    void historyChanged();
    void failed(const QString &message);
    // The queue has run dry and no read-back is pending.
    void idle();

private:
    struct Job {
        QString program;
        QStringList args;
        std::function<void(const RunResult &)> done;
        int delayMs = 0;   // a pause before this one runs
    };
    struct Change {
        QString key, from, to;
    };

    void enqueue(Job job);
    void next();
    void apply(const QString &key, const QString &value, bool record);
    void readMsigd(const QStringList &keys);
    Job readJob(const QStringList &keys, bool retry);
    Job msigdJob(const QStringList &args, std::function<void(const RunResult &)> done) const;
    void readDdc();
    void setState(const QString &state);
    QString classify(const RunResult &result) const;

    Runner *m_runner;
    QString m_sysfsUsb, m_msigd, m_ddcutil, m_lockPath;
    QString m_state = "loading";
    bool m_pictureAvailable = false;
    QVariantMap m_values;
    QList<Job> m_queue;
    bool m_running = false;
    // msigd writes are read back after a pause: the monitor misses a query
    // sent straight after a write.
    QTimer m_reread;
    QStringList m_rereadKeys;
    QList<Change> m_undo, m_redo;
    QTimer m_usbWatch;
    bool m_usbWasPresent = false;
};
