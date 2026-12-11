#pragma once

// Ortak yardımcılar: gerçek dış komut çalıştırma (yalnız sonucu doğrulamak
// için), koşul bekleme ve örnek kaydı.

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QProcess>
#include <QString>
#include <QTest>
#include <QVector>
#include <functional>

namespace e2e {

struct CmdResult {
    int code = -1;
    QString out;
    bool started = false;
};

// Doğrulama amaçlı komut. Ro-Store'un kendi yolundan bağımsızdır.
inline CmdResult run(const QString &program, const QStringList &args, int timeoutMs = 60000)
{
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(program, args);
    CmdResult r;
    r.started = p.waitForStarted(5000);
    if (!r.started)
        return r;
    if (!p.waitForFinished(timeoutMs)) {
        p.kill();
        p.waitForFinished(2000);
    }
    r.code = p.exitStatus() == QProcess::NormalExit ? p.exitCode() : -1;
    r.out = QString::fromLocal8Bit(p.readAll());
    return r;
}

// Olay döngüsünü çalıştırarak koşulu bekler.
inline bool waitFor(const std::function<bool()> &cond, int timeoutMs, int stepMs = 50)
{
    QElapsedTimer t;
    t.start();
    while (!cond()) {
        if (t.elapsed() > timeoutMs)
            return false;
        QTest::qWait(stepMs);
    }
    return true;
}

inline QString envOr(const char *name, const QString &fallback)
{
    const QString v = qEnvironmentVariable(name);
    return v.isEmpty() ? fallback : v;
}

struct Sample {
    qint64 tMs = 0;
    qulonglong downloaded = 0;
    qulonglong total = 0;
    int progress = 0;
    qulonglong speed = 0;
    int state = 0;   // PackageTransaction::State
};

} // namespace e2e
