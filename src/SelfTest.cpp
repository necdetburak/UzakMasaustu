#include "SelfTest.h"
#include "HostService.h"
#include "ViewerSession.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QSslSocket>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>
#include <QUrl>

int runSelfTest(const QString &reportPath)
{
    QFile reportFile(reportPath);
    if (!reportFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
        return 3;
    QTextStream report(&reportFile);
    auto log = [&](const QString &line) {
        report << line << '\n';
        report.flush();
    };

    log(QStringLiteral("TLS backend: %1").arg(QSslSocket::activeBackend()));

    HostService host;
    ViewerSession viewer;
    int frames = 0;
    QSize frameSize;
    bool pinSent = false;
    bool fileSent = false;
    bool ok = false;
    QString failure;

    QElapsedTimer clock;
    clock.start();
    qint64 connectedAt = -1;
    qint64 firstFrameAt = -1;

    QObject::connect(&host, &HostService::errorStringChanged, [&] {
        if (!host.errorString().isEmpty())
            log(QStringLiteral("Host error: %1").arg(host.errorString()));
    });
    QObject::connect(&viewer, &ViewerSession::errorStringChanged, [&] {
        if (!viewer.errorString().isEmpty())
            log(QStringLiteral("Viewer error: %1").arg(viewer.errorString()));
    });
    QObject::connect(&viewer, &ViewerSession::stateChanged, [&] {
        log(QStringLiteral("[%1 ms] viewer state %2").arg(clock.elapsed()).arg(int(viewer.state())));
        if (viewer.state() == ViewerSession::AwaitingPin && !pinSent) {
            pinSent = true;
            log(QStringLiteral("Fingerprint seen by viewer: %1 (host: %2)")
                    .arg(viewer.fingerprint(), host.fingerprint()));
            if (viewer.fingerprint() != host.fingerprint())
                failure = QStringLiteral("fingerprint mismatch");
            viewer.submitPin(host.pin());
        }
        if (viewer.state() == ViewerSession::Connected)
            connectedAt = clock.elapsed();
        if (viewer.state() == ViewerSession::Idle && pinSent && !ok)
            QCoreApplication::exit(2);
    });
    QObject::connect(&viewer, &ViewerSession::frameReady, [&](const QImage &img) {
        if (frames == 0) {
            firstFrameAt = clock.elapsed();
            log(QStringLiteral("Encoder: %1").arg(viewer.encoderName()));
            QDir().mkpath(QFileInfo(reportPath).absolutePath());
            img.save(QFileInfo(reportPath).absolutePath() + QStringLiteral("/selftest_frame.png"));
        }
        ++frames;
        frameSize = img.size();
        if (!fileSent) {
            fileSent = true;
            const QString src = QFileInfo(reportPath).absolutePath() + QStringLiteral("/selftest_send.bin");
            QFile f(src);
            if (!f.open(QIODevice::WriteOnly))
                return;
            f.write(QByteArray(3 * 1024 * 1024 + 123, 'x'));
            f.close();
            viewer.transfers()->sendFiles({QUrl::fromLocalFile(src)});
        }
    });

    bool monitorSwitchTried = false;
    bool monitorSwitchOk = true;
    QObject::connect(&viewer, &ViewerSession::monitorsChanged, [&] {
        log(QStringLiteral("[%1 ms] monitors=%2 current=%3")
                .arg(clock.elapsed()).arg(viewer.monitors().size()).arg(viewer.currentMonitor()));
        if (viewer.monitors().size() > 1 && !monitorSwitchTried) {
            monitorSwitchTried = true;
            monitorSwitchOk = false;
            viewer.selectMonitor(1);
        } else if (monitorSwitchTried && viewer.currentMonitor() == 1) {
            monitorSwitchOk = true;
        }
    });

    host.setEnabled(true);
    if (!host.enabled()) {
        log(QStringLiteral("FAIL: host could not start"));
        return 1;
    }
    log(QStringLiteral("Host listening on port %1, PIN %2").arg(host.port()).arg(host.pin()));

    viewer.connectTo(QStringLiteral("127.0.0.1:%1").arg(host.port()));

    QTimer finish;
    finish.setSingleShot(true);
    QObject::connect(&finish, &QTimer::timeout, [&] { QCoreApplication::exit(0); });
    finish.start(12'000);
    QCoreApplication::exec();

    const QVariantList items = viewer.transfers()->items();
    bool fileOk = false;
    for (const QVariant &v : items) {
        const QVariantMap m = v.toMap();
        log(QStringLiteral("File transfer: %1 state=%2 %3/%4 %5")
                .arg(m.value(QStringLiteral("name")).toString())
                .arg(m.value(QStringLiteral("state")).toInt())
                .arg(m.value(QStringLiteral("transferred")).toLongLong())
                .arg(m.value(QStringLiteral("size")).toLongLong())
                .arg(m.value(QStringLiteral("error")).toString()));
        fileOk = m.value(QStringLiteral("state")).toInt() == FileTransfer::Done;
    }
    for (const QVariant &v : host.transfers()->items()) {
        const QVariantMap m = v.toMap();
        log(QStringLiteral("Host received: %1 state=%2 -> %3")
                .arg(m.value(QStringLiteral("name")).toString())
                .arg(m.value(QStringLiteral("state")).toInt())
                .arg(m.value(QStringLiteral("path")).toString()));
        fileOk = fileOk && m.value(QStringLiteral("state")).toInt() == FileTransfer::Done
            && QFileInfo(m.value(QStringLiteral("path")).toString()).size() == 3 * 1024 * 1024 + 123;
        QFile::remove(m.value(QStringLiteral("path")).toString());
    }

    log(QStringLiteral("Connected after %1 ms, first frame after %2 ms, frames=%3, size=%4x%5, fileOk=%6")
            .arg(connectedAt)
            .arg(firstFrameAt)
            .arg(frames)
            .arg(frameSize.width())
            .arg(frameSize.height())
            .arg(fileOk));
    log(QStringLiteral("Monitor switch tried=%1 ok=%2").arg(monitorSwitchTried).arg(monitorSwitchOk));
    ok = failure.isEmpty() && frames > 0 && fileOk && monitorSwitchOk;
    log(ok ? QStringLiteral("RESULT: PASS") : QStringLiteral("RESULT: FAIL %1").arg(failure));
    viewer.disconnectFromHost();
    host.setEnabled(false);
    return ok ? 0 : 1;
}
