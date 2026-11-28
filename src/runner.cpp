#include "runner.h"

#include <QProcess>
#include <QTimer>
#include <memory>

void ProcessRunner::run(const QString &program, const QStringList &args, Done done) {
    auto *process = new QProcess(this);
    // A monitor that stops answering mustn't hang the queue behind it.
    auto *timeout = new QTimer(process);
    timeout->setSingleShot(true);
    timeout->setInterval(15000);
    QObject::connect(timeout, &QTimer::timeout, process, [process] { process->kill(); });

    auto finished = std::make_shared<bool>(false);
    auto finish = [process, done, finished](const RunResult &result) {
        if (*finished)
            return;
        *finished = true;
        done(result);
        process->deleteLater();
    };
    QObject::connect(process, &QProcess::errorOccurred, process, [process, finish](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            RunResult result;
            result.started = false;
            result.exitCode = -1;
            result.err = process->errorString();
            finish(result);
        }
    });
    QObject::connect(process, &QProcess::finished, process, [process, finish](int code, QProcess::ExitStatus status) {
        RunResult result;
        result.exitCode = status == QProcess::NormalExit ? code : -1;
        result.out = QString::fromUtf8(process->readAllStandardOutput());
        result.err = QString::fromUtf8(process->readAllStandardError());
        finish(result);
    });
    process->start(program, args);
    timeout->start();
}
