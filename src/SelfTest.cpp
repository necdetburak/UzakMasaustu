#include "SelfTest.h"
#include "AgentMedia.h"
#include "FileTransfer.h"
#include "HostCore.h"
#include "LocalMedia.h"
#include "ViewerSession.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QSslSocket>
#include <QTextStream>
#include <QTimer>
#include <QUrl>

#include <memory>

int runSelfTest(const QString &reportPath, bool useAgent)
{
    QFile reportFile(reportPath);
    if (!reportFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
        return 3;
    QTextStream report(&reportFile);
    auto log = [&](const QString &line) {
        report << line << '\n';
        report.flush();
    };
    const QString dir = QFileInfo(reportPath).absolutePath();
    log(QStringLiteral("Mode: %1, TLS backend: %2")
            .arg(useAgent ? QStringLiteral("agent process") : QStringLiteral("in-process"),
                 QSslSocket::activeBackend()));

    // Host side, wired like HostService's local mode.
    QFile::remove(dir + QStringLiteral("/selftest.ini"));
    QSettings settings(dir + QStringLiteral("/selftest.ini"), QSettings::IniFormat);
    std::unique_ptr<MediaEndpoint> media;
    if (useAgent)
        media = std::make_unique<AgentMedia>();
    else
        media = std::make_unique<LocalMedia>();
    HostCore host(media.get(), &settings);
    FileTransfer hostFiles;
    QObject::connect(&host, &HostCore::fileMessage, &hostFiles, &FileTransfer::handleMessage);
    QObject::connect(&host, &HostCore::viewerFlushed, &hostFiles, &FileTransfer::pump);
    QObject::connect(&host, &HostCore::viewerConnectedChanged, [&](bool connected) {
        if (connected)
            hostFiles.attach(FileTransfer::Link{[&](proto::Msg t, const QByteArray &p) { host.sendToViewer(t, p); },
                                                [&] { return host.viewerPendingBytes(); }});
        else
            hostFiles.detach();
    });
    QString lastHostError;
    QObject::connect(&host, &HostCore::changed, [&] {
        const QString e = host.snapshot().value(QStringLiteral("error")).toString();
        if (!e.isEmpty() && e != lastHostError)
            log(QStringLiteral("Host error: %1").arg(e));
        lastHostError = e;
    });

    // Second attempt: PIN in-process, permanent password in agent mode.
    const QString password = QStringLiteral("Test password 42");
    if (useAgent)
        host.setPassword(password);
    const QString pin = host.snapshot().value(QStringLiteral("pin")).toString();
    const QString wrongPin = QString(pin).replace(0, 1, pin.at(0) == QLatin1Char('1') ? QStringLiteral("2")
                                                                                         : QStringLiteral("1"));

    ViewerSession viewer;
    int frames = 0;
    QSize frameSize;
    int pinPrompts = 0;
    bool wrongRejected = false;
    bool fileSent = false;
    QString failure;
    QElapsedTimer clock;
    clock.start();
    qint64 connectedAt = -1;
    qint64 firstFrameAt = -1;

    QObject::connect(&viewer, &ViewerSession::errorStringChanged, [&] {
        if (!viewer.errorString().isEmpty())
            log(QStringLiteral("Viewer error: %1").arg(viewer.errorString()));
    });
    QObject::connect(&viewer, &ViewerSession::stateChanged, [&] {
        log(QStringLiteral("[%1 ms] viewer state %2").arg(clock.elapsed()).arg(int(viewer.state())));
        if (viewer.state() == ViewerSession::AwaitingPin) {
            ++pinPrompts;
            if (pinPrompts == 1) {
                const QString hostFp = host.snapshot().value(QStringLiteral("fingerprint")).toString();
                log(QStringLiteral("Fingerprint seen by viewer: %1 (host: %2)").arg(viewer.fingerprint(), hostFp));
                if (viewer.fingerprint() != hostFp)
                    failure = QStringLiteral("fingerprint mismatch");
                viewer.submitPin(wrongPin);
            } else if (pinPrompts == 2) {
                wrongRejected = !viewer.errorString().isEmpty();
                viewer.submitPin(useAgent ? password : pin);
            } else {
                failure = QStringLiteral("unexpected third PIN prompt");
                viewer.disconnectFromHost();
            }
        }
        if (viewer.state() == ViewerSession::Connected)
            connectedAt = clock.elapsed();
        if (viewer.state() == ViewerSession::Idle && pinPrompts > 0 && connectedAt < 0)
            QCoreApplication::exit(2);
    });
    QObject::connect(&viewer, &ViewerSession::frameReady, [&](const QImage &img) {
        if (frames == 0) {
            firstFrameAt = clock.elapsed();
            log(QStringLiteral("Encoder: %1").arg(viewer.encoderName()));
            img.save(dir + QStringLiteral("/selftest_frame.png"));
        }
        ++frames;
        frameSize = img.size();
        if (!fileSent) {
            fileSent = true;
            QFile f(dir + QStringLiteral("/selftest_send.bin"));
            if (!f.open(QIODevice::WriteOnly))
                return;
            f.write(QByteArray(3 * 1024 * 1024 + 123, 'x'));
            f.close();
            viewer.transfers()->sendFiles({QUrl::fromLocalFile(f.fileName())});
        }
    });

    bool monitorSwitchTried = false;
    bool monitorSwitchOk = true;
    QObject::connect(&viewer, &ViewerSession::monitorsChanged, [&] {
        log(QStringLiteral("[%1 ms] monitors=%2 current=%3")
                .arg(clock.elapsed())
                .arg(viewer.monitors().size())
                .arg(viewer.currentMonitor()));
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
    const int port = host.snapshot().value(QStringLiteral("port")).toInt();
    log(QStringLiteral("Host listening on port %1, PIN %2").arg(port).arg(pin));
    viewer.connectTo(QStringLiteral("127.0.0.1:%1").arg(port));

    QTimer finish;
    finish.setSingleShot(true);
    QObject::connect(&finish, &QTimer::timeout, [] { QCoreApplication::exit(0); });
    finish.start(14'000);
    QCoreApplication::exec();

    bool fileOk = false;
    for (const QVariant &v : viewer.transfers()->items()) {
        const QVariantMap m = v.toMap();
        log(QStringLiteral("File sent: %1 state=%2 %3/%4 %5")
                .arg(m.value(QStringLiteral("name")).toString())
                .arg(m.value(QStringLiteral("state")).toInt())
                .arg(m.value(QStringLiteral("transferred")).toLongLong())
                .arg(m.value(QStringLiteral("size")).toLongLong())
                .arg(m.value(QStringLiteral("error")).toString()));
        fileOk = m.value(QStringLiteral("state")).toInt() == FileTransfer::Done;
    }
    for (const QVariant &v : hostFiles.items()) {
        const QVariantMap m = v.toMap();
        const QString path = m.value(QStringLiteral("path")).toString();
        log(QStringLiteral("Host received: state=%1 -> %2").arg(m.value(QStringLiteral("state")).toInt()).arg(path));
        fileOk = fileOk && m.value(QStringLiteral("state")).toInt() == FileTransfer::Done
            && QFileInfo(path).size() == 3 * 1024 * 1024 + 123;
        QFile::remove(path);
    }
    QFile::remove(dir + QStringLiteral("/selftest_send.bin"));

    log(QStringLiteral("Wrong secret rejected=%1, connected after %2 ms, first frame after %3 ms, frames=%4, "
                       "size=%5x%6, fileOk=%7")
            .arg(wrongRejected)
            .arg(connectedAt)
            .arg(firstFrameAt)
            .arg(frames)
            .arg(frameSize.width())
            .arg(frameSize.height())
            .arg(fileOk));
    log(QStringLiteral("Monitor switch tried=%1 ok=%2").arg(monitorSwitchTried).arg(monitorSwitchOk));
    const bool ok = failure.isEmpty() && wrongRejected && frames > 0 && fileOk && monitorSwitchOk;
    log(ok ? QStringLiteral("RESULT: PASS") : QStringLiteral("RESULT: FAIL %1").arg(failure));
    viewer.disconnectFromHost();
    host.setEnabled(false);
    return ok ? 0 : 1;
}
