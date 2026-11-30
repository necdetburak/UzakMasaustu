#include "Language.h"
#include "SelfTest.h"

#include <QDir>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QSslSocket>

#include <windows.h>
#include <mfapi.h>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName(QStringLiteral("UzakMasaustu"));
    QGuiApplication::setApplicationName(QStringLiteral("UzakMasaustu"));
    QGuiApplication::setApplicationVersion(QStringLiteral("0.1"));

    // Use the Windows-native TLS stack so no OpenSSL DLLs are needed.
    if (QSslSocket::availableBackends().contains(QLatin1String("schannel")))
        QSslSocket::setActiveBackend(QStringLiteral("schannel"));

    const HRESULT mfResult = MFStartup(MF_VERSION, MFSTARTUP_LITE);
    if (FAILED(mfResult))
        qWarning("MFStartup failed: 0x%08lx", static_cast<unsigned long>(mfResult));

    QQuickStyle::setStyle(QStringLiteral("Fusion"));

    int rc = 0;
    const QStringList args = QCoreApplication::arguments();
    if (const qsizetype i = args.indexOf(QStringLiteral("--selftest")); i >= 0) {
        const QString report = i + 1 < args.size() ? args.at(i + 1)
                                                   : QDir::tempPath() + QStringLiteral("/uzm_selftest.txt");
        rc = runSelfTest(report);
    } else {
        QQmlApplicationEngine engine;
        Language::initialize(&engine);
        QObject::connect(
            &engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(-1); },
            Qt::QueuedConnection);
        engine.loadFromModule("UzakMasaustu", "Main");
        rc = QGuiApplication::exec();
    }

    if (SUCCEEDED(mfResult))
        MFShutdown();
    return rc;
}
