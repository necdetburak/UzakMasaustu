#include "Agent.h"
#include "Language.h"
#include "SelfTest.h"
#include "ServiceHost.h"
#include "WinService.h"

#include <QCoreApplication>
#include <QDir>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QSslSocket>

#include <windows.h>
#include <mfapi.h>

#include <cstring>
#include <memory>

namespace {

void setAppIdentity()
{
    QCoreApplication::setOrganizationName(QStringLiteral("UzakMasaustu"));
    QCoreApplication::setApplicationName(QStringLiteral("UzakMasaustu"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.2.2"));
}

void useSchannel()
{
    // Use the Windows-native TLS stack so no OpenSSL DLLs are needed.
    if (QSslSocket::availableBackends().contains(QLatin1String("schannel")))
        QSslSocket::setActiveBackend(QStringLiteral("schannel"));
}

// RAII Media Foundation startup.
struct MediaFoundation {
    HRESULT hr = MFStartup(MF_VERSION, MFSTARTUP_LITE);
    MediaFoundation()
    {
        if (FAILED(hr))
            qWarning("MFStartup failed: 0x%08lx", static_cast<unsigned long>(hr));
    }
    ~MediaFoundation()
    {
        if (SUCCEEDED(hr))
            MFShutdown();
    }
};

bool hasArg(int argc, char *argv[], const char *name)
{
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], name) == 0)
            return true;
    }
    return false;
}

} // namespace

int main(int argc, char *argv[])
{
    // --- background modes (no GUI) ---------------------------------------
    if (hasArg(argc, argv, "--service")) {
        QCoreApplication app(argc, argv);
        setAppIdentity();
        winsvc::installFileLogger(QStringLiteral("service"));
        useSchannel();
        return winsvc::run(app, [] {
            auto host = std::make_shared<ServiceHost>();
            return std::function<void()>([host]() mutable { host.reset(); });
        });
    }

    if (hasArg(argc, argv, "--agent")) {
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        QCoreApplication app(argc, argv);
        setAppIdentity();
        const QStringList args = QCoreApplication::arguments();
        const qsizetype i = args.indexOf(QStringLiteral("--agent"));
        if (i < 0 || i + 2 >= args.size())
            return 2;
        if (winsvc::isLocalSystem())
            winsvc::installFileLogger(QStringLiteral("agent"));
        MediaFoundation mf;
        return runAgent(args.at(i + 1), QByteArray::fromHex(args.at(i + 2).toLatin1()));
    }

    if (hasArg(argc, argv, "--install-service") || hasArg(argc, argv, "--uninstall-service")) {
        QCoreApplication app(argc, argv);
        setAppIdentity();
        winsvc::installFileLogger(QStringLiteral("install"));
        return hasArg(argc, argv, "--install-service") ? winsvc::install() : winsvc::uninstall();
    }

    // --- desktop UI ----------------------------------------------------------
    QGuiApplication app(argc, argv);
    setAppIdentity();
    useSchannel();
    MediaFoundation mf;
    QQuickStyle::setStyle(QStringLiteral("Fusion"));

    const QStringList args = QCoreApplication::arguments();
    if (const qsizetype i = args.indexOf(QStringLiteral("--selftest")); i >= 0) {
        // --selftest [agent|service] [report-path]
        SelfTestMode mode = SelfTestMode::InProcess;
        bool network = false;
        QString report = QDir::tempPath() + QStringLiteral("/uzm_selftest.txt");
        for (qsizetype k = i + 1; k < args.size(); ++k) {
            if (args.at(k) == QLatin1String("agent"))
                mode = SelfTestMode::Agent;
            else if (args.at(k) == QLatin1String("service"))
                mode = SelfTestMode::Service;
            else if (args.at(k) == QLatin1String("network"))
                network = true;
            else
                report = args.at(k);
        }
        return network ? runNetworkSelfTest(report) : runSelfTest(report, mode);
    }

    QQmlApplicationEngine engine;
    Language::initialize(&engine);
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(-1); },
        Qt::QueuedConnection);
    engine.loadFromModule("UzakMasaustu", "Main");
    return QGuiApplication::exec();
}
