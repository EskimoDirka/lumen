#pragma once

#include <QObject>
#include <QStringList>
#include <functional>

// Runs one command-line tool and reports how it ended. lumen talks to the
// monitor only through msigd (USB) and ddcutil (DDC/CI), so tests swap in a
// fake runner that plays back recorded output.
struct RunResult {
    bool started = true;   // false when the program couldn't be found or run
    int exitCode = 0;
    QString out;
    QString err;
};

class Runner {
public:
    using Done = std::function<void(const RunResult &)>;
    virtual ~Runner() = default;
    virtual void run(const QString &program, const QStringList &args, Done done) = 0;
};

class ProcessRunner : public QObject, public Runner {
    Q_OBJECT
public:
    explicit ProcessRunner(QObject *parent = nullptr) : QObject(parent) {}
    void run(const QString &program, const QStringList &args, Done done) override;
};
