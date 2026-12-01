#include "SelfTest.h"
#include "AgentMedia.h"
#include "FileTransfer.h"
#include "HostCore.h"
#include "HostService.h"
#include "LocalMedia.h"
#include "NetworkInfo.h"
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

#include <functional>
#include <memory>

namespace {
// Uniform access to the sharing side for the three test modes.
struct TestHost {
    std::function<QVariantMap()> state;
    std::function<void(bool)> setEnabled;
    FileTransfer *files = nullptr;
};

// Waits (running the event loop) until pred() is true or the timeout hits.
bool waitFor(const std::function<bool()> &pred, int timeoutMs)
{
    QElapsedTimer t;
    t.start();
    while (!pred() && t.elapsed() < timeoutMs)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    return pred();
}
} // namespace

int runSelfTest(const QString &reportPath, SelfTestMode mode)
{
    const bool useAgent = mode == SelfTestMode::Agent;
    QFile reportFile(reportPath);
    if (!reportFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
        return 3;
    QTextStream report(&reportFile);
    auto log = [&](const QString &line) {
        report << line << '\n';
        report.flush();
    };
    const QString dir = QFileInfo(reportPath).absolutePath();
    static const char *const modeNames[] = {"in-process", "agent process", "installed service"};
    log(QStringLiteral("Mode: %1, TLS backend: %2")
            .arg(QLatin1StringView(modeNames[int(mode)]), QSslSocket::activeBackend()));

    // Host side. In-process/agent: HostCore wired like HostService's local
    // mode. Service: the real UI facade talking to the installed service.
    QFile::remove(dir + QStringLiteral("/selftest.ini"));
    QSettings settings(dir + QStringLiteral("/selftest.ini"), QSettings::IniFormat);
    std::unique_ptr<MediaEndpoint> media;
    std::unique_ptr<HostCore> core;
    std::unique_ptr<FileTransfer> coreFiles;
    std::unique_ptr<HostService> facade;
    TestHost host;
    const QString password = QStringLiteral("Test password 42");

    if (mode == SelfTestMode::Service) {
        facade = std::make_unique<HostService>();
        // Turn sharing on immediately, while the on-demand service is still
        // starting (regression: this request used to be dropped).
        facade->setEnabled(true);
        waitFor([&] { return facade->serviceMode(); }, 10000);
        if (!waitFor([&] { return facade->status() == HostService::Waiting; }, 5000))
            log(QStringLiteral("FAIL: early enable request was lost (status %1)").arg(int(facade->status())));
        else
            log(QStringLiteral("Early enable request applied; listening on port %1").arg(facade->port()));
        if (!facade->serviceMode()) {
            log(QStringLiteral("FAIL: the service is not running or its control pipe is unreachable"));
            return 1;
        }
        HostService *f = facade.get();
        host.state = [f] {
            return QVariantMap{{QStringLiteral("enabled"), f->enabled()},
                               {QStringLiteral("pin"), f->pin()},
                               {QStringLiteral("port"), f->port()},
                               {QStringLiteral("fingerprint"), f->fingerprint()},
                               {QStringLiteral("error"), f->errorString()}};
        };
        host.setEnabled = [f](bool on) { f->setEnabled(on); };
        host.files = f->transfers();
        waitFor([f] { return !f->pin().isEmpty(); }, 3000);
    } else {
        if (useAgent)
            media = std::make_unique<AgentMedia>();
        else
            media = std::make_unique<LocalMedia>();
        core = std::make_unique<HostCore>(media.get(), &settings);
        coreFiles = std::make_unique<FileTransfer>();
        HostCore *c = core.get();
        FileTransfer *files = coreFiles.get();
        QObject::connect(c, &HostCore::fileMessage, files, &FileTransfer::handleMessage);
        QObject::connect(c, &HostCore::viewerFlushed, files, &FileTransfer::pump);
        QObject::connect(c, &HostCore::viewerConnectedChanged, files, [c, files](bool connected) {
            if (connected)
                files->attach(FileTransfer::Link{[c](proto::Msg t, const QByteArray &p) { c->sendToViewer(t, p); },
                                                 [c] { return c->viewerPendingBytes(); }});
            else
                files->detach();
        });
        host.state = [c] { return c->snapshot(); };
        host.setEnabled = [c](bool on) { c->setEnabled(on); };
        host.files = files;
        // Second attempt uses the permanent password in agent mode.
        if (useAgent)
            c->setPassword(password);
    }

    const QString pin = host.state().value(QStringLiteral("pin")).toString();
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
                const QString hostFp = host.state().value(QStringLiteral("fingerprint")).toString();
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
    if (!waitFor([&] { return host.state().value(QStringLiteral("port")).toInt() > 0; }, 5000)) {
        log(QStringLiteral("FAIL: host could not start: %1").arg(host.state().value(QStringLiteral("error")).toString()));
        host.setEnabled(false);
        return 1;
    }
    const int port = host.state().value(QStringLiteral("port")).toInt();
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
    for (const QVariant &v : host.files->items()) {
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
    if (facade) // let the control message reach the service
        waitFor([&] { return !facade->enabled(); }, 3000);
    return ok ? 0 : 1;
}

int runNetworkSelfTest(const QString &reportPath)
{
    QFile reportFile(reportPath);
    if (!reportFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
        return 3;
    QTextStream report(&reportFile);

    // Router (UPnP) only; never contacts the internet.
    NetworkInfo info;
    waitFor([&] { return info.externalState() != NetworkInfo::Checking; }, 8000);
    for (const QVariant &v : info.localAddresses()) {
        const QVariantMap m = v.toMap();
        report << "Local: " << m.value(QStringLiteral("address")).toString() << " ("
               << m.value(QStringLiteral("interfaceName")).toString() << ")\n";
    }
    static const char *const states[] = {"idle", "checking", "known", "unavailable"};
    report << "External via router: state=" << states[int(info.externalState())]
           << " address=" << info.externalAddress() << " cgnat=" << info.behindCgnat() << "\n";
    report.flush();
    return info.localAddresses().isEmpty() ? 1 : 0;
}
