#include "HostService.h"
#include "HostCore.h"
#include "LocalMedia.h"
#include "MessageChannel.h"
#include "WinService.h"

#include <QCoreApplication>
#include <QDir>
#include <QLocalSocket>
#include <QNetworkInterface>
#include <QSysInfo>

#include <windows.h>
#include <shellapi.h>

namespace {
constexpr int ModeCheckIntervalMs = 3000;
constexpr int StartPollIntervalMs = 300;
constexpr int ServiceStartGraceMs = 8000;
constexpr int ServiceStartRetryMs = 15000;
}

HostService::HostService(QObject *parent)
    : QObject(parent)
    , m_transfers(new FileTransfer(this))
{
    m_settings.beginGroup(QStringLiteral("host"));
    m_modeTimer.setInterval(ModeCheckIntervalMs);
    connect(&m_modeTimer, &QTimer::timeout, this, &HostService::refreshMode);
    m_modeTimer.start();
    m_serviceTimer.setInterval(300);
    connect(&m_serviceTimer, &QTimer::timeout, this, &HostService::pollElevated);
    connect(qApp, &QCoreApplication::aboutToQuit, this, &HostService::stopServiceOnExit);
    refreshMode();
}

HostService::~HostService()
{
    if (m_control)
        m_control->disconnect(this);
    leaveLocalMode();
    if (m_serviceProcess)
        CloseHandle(m_serviceProcess);
}

// --- state accessors -------------------------------------------------------

bool HostService::enabled() const
{
    if (m_pendingEnabled >= 0)
        return m_pendingEnabled > 0;
    return value("enabled").toBool();
}
HostService::Status HostService::status() const { return Status(value("status").toInt()); }
QString HostService::pin() const { return value("pin").toString(); }
int HostService::port() const { return value("port").toInt(); }
QString HostService::fingerprint() const { return value("fingerprint").toString(); }
QString HostService::viewerName() const { return value("viewerName").toString(); }
QString HostService::viewerAddress() const { return value("viewerAddress").toString(); }
bool HostService::allowControl() const { return value("allowControl").toBool(); }
bool HostService::lanOnly() const { return value("lanOnly").toBool(); }
bool HostService::hasPassword() const { return value("hasPassword").toBool(); }
QString HostService::encoderName() const { return value("encoderName").toString(); }
QString HostService::errorString() const { return value("error").toString(); }

QString HostService::hostName() const
{
    return QSysInfo::machineHostName();
}

QStringList HostService::addresses() const
{
    QStringList list;
    if (!enabled())
        return list;
    const auto ifaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface &iface : ifaces) {
        const auto f = iface.flags();
        if (!(f & QNetworkInterface::IsUp) || !(f & QNetworkInterface::IsRunning) || (f & QNetworkInterface::IsLoopBack))
            continue;
        for (const QNetworkAddressEntry &e : iface.addressEntries()) {
            if (e.ip().protocol() == QAbstractSocket::IPv4Protocol && !e.ip().isLinkLocal())
                list << e.ip().toString();
        }
    }
    return list;
}

// --- commands ----------------------------------------------------------------

void HostService::sendControl(proto::Msg type, const QByteArray &payload)
{
    if (m_control)
        m_control->send(type, payload);
}

void HostService::setEnabled(bool on)
{
    if (m_core) {
        m_core->setEnabled(on);
    } else if (m_control) {
        sendControl(proto::Msg::SetEnabled, proto::pack(on));
    } else {
        // Neither backend is up yet (the service is still starting):
        // remember the request and apply it once connected.
        m_pendingEnabled = on;
        emit changed();
    }
}

void HostService::applyPendingCommands()
{
    if (m_pendingEnabled < 0)
        return;
    const bool on = m_pendingEnabled > 0;
    m_pendingEnabled = -1;
    setEnabled(on);
}

bool HostService::starting() const
{
    return !m_core && !m_control;
}

void HostService::setAllowControl(bool allow)
{
    if (m_core)
        m_core->setAllowControl(allow);
    else
        sendControl(proto::Msg::SetAllowControl, proto::pack(allow));
}

void HostService::setLanOnly(bool lanOnly)
{
    if (m_core)
        m_core->setLanOnly(lanOnly);
    else
        sendControl(proto::Msg::SetLanOnly, proto::pack(lanOnly));
}

void HostService::setPassword(const QString &password)
{
    if (m_core)
        m_core->setPassword(password);
    else
        sendControl(proto::Msg::SetPassword, proto::pack(password));
}

void HostService::regeneratePin()
{
    if (m_core)
        m_core->regeneratePin();
    else
        sendControl(proto::Msg::RegeneratePin);
}

void HostService::disconnectViewer()
{
    if (m_core)
        m_core->disconnectViewer();
    else
        sendControl(proto::Msg::DisconnectViewer);
}

void HostService::applyState(const QVariantMap &state)
{
    const bool wasConnected = status() == Connected;
    m_state = state;
    const bool connected = status() == Connected;
    if (connected != wasConnected) {
        if (!connected) {
            m_transfers->detach();
        } else if (m_core) {
            m_transfers->attach(FileTransfer::Link{
                [this](proto::Msg t, const QByteArray &p) {
                    if (m_core)
                        m_core->sendToViewer(t, p);
                },
                [this] { return m_core ? m_core->viewerPendingBytes() : qint64(0); }});
        } else if (m_control) {
            m_transfers->attach(m_control);
        }
    }
    emit changed();
}

// --- mode selection --------------------------------------------------------

void HostService::refreshMode()
{
    const bool installed = winsvc::isInstalled();
    if (installed != m_serviceInstalled) {
        m_serviceInstalled = installed;
        emit serviceChanged();
    }
    if (m_control)
        return;
    // Don't yank an active local session away.
    if (m_core && m_core->status() >= HostCore::Authenticating)
        return;
    if (winsvc::isRunning()) {
        if (connectToService()) {
            m_modeTimer.setInterval(ModeCheckIntervalMs);
            return;
        }
    } else if (installed && !m_serviceProcess) {
        // The service runs only while this app is open: start it on demand
        // (stopped again in stopServiceOnExit()).
        if (!m_startClock.isValid() || m_startClock.elapsed() > ServiceStartRetryMs) {
            if (winsvc::start()) {
                m_startClock.start();
                m_modeTimer.setInterval(StartPollIntervalMs);
            }
        }
    }
    // While the service is coming up, don't start sharing in-process.
    if (m_startClock.isValid() && m_startClock.elapsed() < ServiceStartGraceMs)
        return;
    m_modeTimer.setInterval(ModeCheckIntervalMs);
    if (!m_core)
        enterLocalMode();
}

void HostService::stopServiceOnExit()
{
    if (m_control) {
        m_control->disconnect(this);
        m_control->close();
    }
    if (winsvc::isInstalled())
        winsvc::stop();
}

void HostService::enterLocalMode()
{
    m_localMedia = new LocalMedia(this);
    m_core = new HostCore(m_localMedia, &m_settings, this);
    connect(m_core, &HostCore::changed, this, [this] { applyState(m_core->snapshot()); });
    connect(m_core, &HostCore::fileMessage, m_transfers, &FileTransfer::handleMessage);
    connect(m_core, &HostCore::viewerFlushed, m_transfers, &FileTransfer::pump);
    applyState(m_core->snapshot());
    emit serviceChanged(); // "starting" is over
    applyPendingCommands();
}

void HostService::leaveLocalMode()
{
    if (!m_core)
        return;
    m_core->disconnect(this);
    m_core->disconnect(m_transfers);
    delete m_core;
    m_core = nullptr;
    delete m_localMedia;
    m_localMedia = nullptr;
    m_transfers->detach();
}

bool HostService::connectToService()
{
    unsigned long servicePid = 0;
    if (!winsvc::isRunning(&servicePid))
        return false;
    auto *socket = new QLocalSocket;
    socket->connectToServer(QString::fromLatin1(proto::ControlPipeName));
    if (!socket->waitForConnected(1000)) {
        delete socket;
        return false;
    }
    // Make sure the pipe really belongs to the service, not an impostor
    // that created the same name first.
    ULONG serverPid = 0;
    if (!GetNamedPipeServerProcessId(reinterpret_cast<HANDLE>(socket->socketDescriptor()), &serverPid)
        || serverPid != servicePid) {
        qWarning("Control pipe is not owned by the service (pid %lu vs %lu)", serverPid, servicePid);
        delete socket;
        return false;
    }

    leaveLocalMode();
    m_control = new MessageChannel(socket, this);
    connect(m_control, &MessageChannel::messageReceived, this, &HostService::onControlMessage);
    connect(m_control, &MessageChannel::bytesFlushed, m_transfers, &FileTransfer::pump);
    connect(m_control, &MessageChannel::closed, this, [this] {
        m_control->deleteLater();
        m_control = nullptr;
        m_transfers->detach();
        emit serviceChanged();
        refreshMode(); // falls back to local mode
    });
    emit serviceChanged();
    applyPendingCommands();
    return true;
}

void HostService::onControlMessage(proto::Msg type, const QByteArray &payload)
{
    if (type == proto::Msg::Status) {
        QDataStream in(payload);
        proto::prepare(in);
        QVariantMap state;
        in >> state;
        applyState(state);
        return;
    }
    m_transfers->handleMessage(type, payload);
}

// --- service installation (elevated) -----------------------------------------

void HostService::installService()
{
    runElevated(QStringLiteral("--install-service"), tr("Installing the service..."));
}

void HostService::uninstallService()
{
    runElevated(QStringLiteral("--uninstall-service"), tr("Removing the service..."));
}

void HostService::runElevated(const QString &argument, const QString &busyText)
{
    if (m_serviceProcess)
        return;
    const std::wstring exe = QDir::toNativeSeparators(QCoreApplication::applicationFilePath()).toStdWString();
    const std::wstring args = argument.toStdWString();
    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof sei;
    sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
    sei.lpVerb = L"runas";
    sei.lpFile = exe.c_str();
    sei.lpParameters = args.c_str();
    sei.nShow = SW_HIDE;
    if (!ShellExecuteExW(&sei) || !sei.hProcess) {
        m_serviceMessage = GetLastError() == ERROR_CANCELLED ? tr("Administrator permission was not given.")
                                                             : tr("Could not start the installer.");
        emit serviceChanged();
        return;
    }
    // Uninstalling stops the service; drop our connection first.
    if (argument == QLatin1String("--uninstall-service") && m_control)
        m_control->close();
    m_pendingAction = argument;
    m_serviceProcess = sei.hProcess;
    m_serviceMessage = busyText;
    m_serviceTimer.start();
    emit serviceChanged();
}

void HostService::pollElevated()
{
    if (!m_serviceProcess || WaitForSingleObject(m_serviceProcess, 0) == WAIT_TIMEOUT)
        return;
    DWORD code = 1;
    GetExitCodeProcess(m_serviceProcess, &code);
    CloseHandle(m_serviceProcess);
    m_serviceProcess = nullptr;
    m_serviceTimer.stop();
    const bool install = m_pendingAction == QLatin1String("--install-service");
    if (code == 0)
        m_serviceMessage = install ? tr("The service is installed and running.") : tr("The service was removed.");
    else
        m_serviceMessage = (install ? tr("Installing the service failed (code %1). Details: %2")
                                    : tr("Removing the service failed (code %1). Details: %2"))
                               .arg(code)
                               .arg(QDir::toNativeSeparators(winsvc::dataDir()));
    emit serviceChanged();
    refreshMode();
}
