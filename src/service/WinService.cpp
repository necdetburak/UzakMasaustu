#include "WinService.h"
#include "Protocol.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QMutex>
#include <QProcess>
#include <QSettings>

#include <windows.h>
#include <aclapi.h>
#include <sddl.h>

#include <atomic>
#include <thread>

namespace winsvc {

namespace {

constexpr wchar_t DisplayName[] = L"Uzak Masa\u00fcst\u00fc";
constexpr wchar_t Description[] =
    L"Uzak Masa\u00fcst\u00fc arka plan servisi: UAC, kilit ekran\u0131 ve Ctrl+Alt+Del deste\u011fi.";
const QString FirewallRule = QStringLiteral("UzakMasaustu");

struct ScHandle {
    SC_HANDLE h = nullptr;
    ScHandle(SC_HANDLE handle) : h(handle) {}
    ~ScHandle() { if (h) CloseServiceHandle(h); }
    operator SC_HANDLE() const { return h; }
    explicit operator bool() const { return h != nullptr; }
};

void printError(const char *what)
{
    qWarning("%s failed: error %lu", what, GetLastError());
}

bool waitForState(SC_HANDLE svc, DWORD wanted, int timeoutMs)
{
    SERVICE_STATUS_PROCESS st{};
    DWORD needed = 0;
    for (int waited = 0; waited <= timeoutMs; waited += 250) {
        if (!QueryServiceStatusEx(svc, SC_STATUS_PROCESS_INFO, reinterpret_cast<BYTE *>(&st), sizeof st, &needed))
            return false;
        if (st.dwCurrentState == wanted)
            return true;
        Sleep(250);
    }
    return false;
}

void stopService(SC_HANDLE svc)
{
    SERVICE_STATUS st{};
    if (ControlService(svc, SERVICE_CONTROL_STOP, &st))
        waitForState(svc, SERVICE_STOPPED, 15000);
}

void configureFirewall(bool add)
{
    QProcess::execute(QStringLiteral("netsh"), {QStringLiteral("advfirewall"), QStringLiteral("firewall"),
                                                QStringLiteral("delete"), QStringLiteral("rule"),
                                                QStringLiteral("name=") + FirewallRule});
    if (!add)
        return;
    const QString exe = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
    QProcess::execute(QStringLiteral("netsh"),
                      {QStringLiteral("advfirewall"), QStringLiteral("firewall"), QStringLiteral("add"),
                       QStringLiteral("rule"), QStringLiteral("name=") + FirewallRule, QStringLiteral("dir=in"),
                       QStringLiteral("action=allow"), QStringLiteral("program=") + exe, QStringLiteral("enable=yes"),
                       QStringLiteral("profile=any")});
}

// Allow services to simulate Ctrl+Alt+Del (SendSAS). 0=none, 1=services,
// 2=ease of access apps, 3=both.
void allowSoftwareSas()
{
    QSettings policy(QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Policies\\System"),
                     QSettings::Registry64Format);
    const int current = policy.value(QStringLiteral("SoftwareSASGeneration"), 0).toInt();
    if (!(current & 1))
        policy.setValue(QStringLiteral("SoftwareSASGeneration"), current | 1);
}

// --- running under the SCM ------------------------------------------------

SERVICE_STATUS_HANDLE g_statusHandle = nullptr;
HANDLE g_startedEvent = nullptr;
HANDLE g_stoppedEvent = nullptr;
std::atomic_bool g_dispatcherFailed{false};

void report(DWORD state, DWORD exitCode = NO_ERROR)
{
    if (!g_statusHandle)
        return;
    SERVICE_STATUS st{};
    st.dwServiceType = SERVICE_WIN32_OWN_PROCESS;
    st.dwCurrentState = state;
    st.dwControlsAccepted = state == SERVICE_RUNNING ? (SERVICE_ACCEPT_STOP | SERVICE_ACCEPT_SHUTDOWN) : 0;
    st.dwWin32ExitCode = exitCode;
    st.dwWaitHint = state == SERVICE_STOP_PENDING ? 10000 : 0;
    SetServiceStatus(g_statusHandle, &st);
}

DWORD WINAPI controlHandler(DWORD control, DWORD, LPVOID, LPVOID)
{
    switch (control) {
    case SERVICE_CONTROL_STOP:
    case SERVICE_CONTROL_SHUTDOWN:
        report(SERVICE_STOP_PENDING);
        if (QCoreApplication *app = QCoreApplication::instance())
            QMetaObject::invokeMethod(app, &QCoreApplication::quit, Qt::QueuedConnection);
        return NO_ERROR;
    case SERVICE_CONTROL_INTERROGATE:
        return NO_ERROR;
    default:
        return ERROR_CALL_NOT_IMPLEMENTED;
    }
}

void WINAPI serviceMain(DWORD, LPWSTR *)
{
    g_statusHandle = RegisterServiceCtrlHandlerExW(proto::ServiceName, controlHandler, nullptr);
    report(SERVICE_RUNNING);
    SetEvent(g_startedEvent);
    WaitForSingleObject(g_stoppedEvent, INFINITE);
    report(SERVICE_STOPPED);
}

// --- logging -----------------------------------------------------------------

QMutex g_logMutex;
QString g_logPath;

void fileMessageHandler(QtMsgType type, const QMessageLogContext &, const QString &msg)
{
    static const char *const names[] = {"debug", "warning", "critical", "fatal", "info"};
    QMutexLocker lock(&g_logMutex);
    QFile f(g_logPath);
    if (f.size() > 2 * 1024 * 1024) {
        QFile::remove(g_logPath + QStringLiteral(".old"));
        QFile::rename(g_logPath, g_logPath + QStringLiteral(".old"));
    }
    if (f.open(QIODevice::Append | QIODevice::Text)) {
        const QString line = QStringLiteral("%1 [%2] %3\n")
                                 .arg(QDateTime::currentDateTime().toString(Qt::ISODateWithMs),
                                      QLatin1StringView(names[qBound(0, int(type), 4)]), msg);
        f.write(line.toUtf8());
    }
}

} // namespace

bool isInstalled()
{
    ScHandle scm(OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT));
    if (!scm)
        return false;
    ScHandle svc(OpenServiceW(scm, proto::ServiceName, SERVICE_QUERY_STATUS));
    return bool(svc);
}

bool isRunning(unsigned long *pid)
{
    ScHandle scm(OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT));
    if (!scm)
        return false;
    ScHandle svc(OpenServiceW(scm, proto::ServiceName, SERVICE_QUERY_STATUS));
    if (!svc)
        return false;
    SERVICE_STATUS_PROCESS st{};
    DWORD needed = 0;
    if (!QueryServiceStatusEx(svc, SC_STATUS_PROCESS_INFO, reinterpret_cast<BYTE *>(&st), sizeof st, &needed))
        return false;
    if (pid)
        *pid = st.dwProcessId;
    return st.dwCurrentState == SERVICE_RUNNING;
}

bool start()
{
    ScHandle scm(OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT));
    if (!scm)
        return false;
    ScHandle svc(OpenServiceW(scm, proto::ServiceName, SERVICE_START));
    if (!svc)
        return false;
    return StartServiceW(svc, 0, nullptr) || GetLastError() == ERROR_SERVICE_ALREADY_RUNNING;
}

bool stop()
{
    ScHandle scm(OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT));
    if (!scm)
        return false;
    ScHandle svc(OpenServiceW(scm, proto::ServiceName, SERVICE_STOP | SERVICE_QUERY_STATUS));
    if (!svc)
        return false;
    SERVICE_STATUS st{};
    return ControlService(svc, SERVICE_CONTROL_STOP, &st) || GetLastError() == ERROR_SERVICE_NOT_ACTIVE;
}

int install()
{
    const std::wstring exe = QDir::toNativeSeparators(QCoreApplication::applicationFilePath()).toStdWString();
    const std::wstring command = L"\"" + exe + L"\" --service";

    ScHandle scm(OpenSCManagerW(nullptr, nullptr, SC_MANAGER_ALL_ACCESS));
    if (!scm) {
        printError("OpenSCManager (administrator rights required)");
        return 2;
    }
    ScHandle svc(OpenServiceW(scm, proto::ServiceName, SERVICE_ALL_ACCESS));
    if (svc) {
        stopService(svc);
        if (!ChangeServiceConfigW(svc, SERVICE_WIN32_OWN_PROCESS, SERVICE_DEMAND_START, SERVICE_ERROR_NORMAL,
                                  command.c_str(), nullptr, nullptr, nullptr, nullptr, nullptr, DisplayName)) {
            printError("ChangeServiceConfig");
            return 3;
        }
    } else {
        svc.h = CreateServiceW(scm, proto::ServiceName, DisplayName, SERVICE_ALL_ACCESS, SERVICE_WIN32_OWN_PROCESS,
                               SERVICE_DEMAND_START, SERVICE_ERROR_NORMAL, command.c_str(), nullptr, nullptr, nullptr,
                               nullptr, nullptr);
        if (!svc) {
            printError("CreateService");
            return 3;
        }
    }

    SERVICE_DESCRIPTIONW desc{const_cast<LPWSTR>(Description)};
    ChangeServiceConfig2W(svc, SERVICE_CONFIG_DESCRIPTION, &desc);

    SC_ACTION actions[3] = {{SC_ACTION_RESTART, 5000}, {SC_ACTION_RESTART, 5000}, {SC_ACTION_RESTART, 30000}};
    SERVICE_FAILURE_ACTIONSW failure{};
    failure.dwResetPeriod = 24 * 3600;
    failure.cActions = 3;
    failure.lpsaActions = actions;
    ChangeServiceConfig2W(svc, SERVICE_CONFIG_FAILURE_ACTIONS, &failure);

    configureFirewall(true);
    allowSoftwareSas();
    ensureDataDir();

    // Started on demand: the desktop app starts it when opened and stops it
    // when closed. Let signed-in (interactive) users do that without UAC.
    // SY/BA keep the Windows defaults; IU additionally gets RP (start) and WP (stop).
    PSECURITY_DESCRIPTOR sd = nullptr;
    if (ConvertStringSecurityDescriptorToSecurityDescriptorW(
            L"D:(A;;CCLCSWRPWPDTLOCRRC;;;SY)(A;;CCDCLCSWRPWPDTLOCRSDRCWDWO;;;BA)"
            L"(A;;CCLCSWRPWPLOCRRC;;;IU)(A;;CCLCSWLOCRRC;;;SU)",
            SDDL_REVISION_1, &sd, nullptr)) {
        if (!SetServiceObjectSecurity(svc, DACL_SECURITY_INFORMATION, sd))
            printError("SetServiceObjectSecurity");
        LocalFree(sd);
    }
    // An upgrade may have left the old instance running (or the SCM may have
    // restarted it after the installer replaced its files): leave it stopped
    // until the app is opened.
    stopService(svc);
    return 0;
}

int uninstall()
{
    ScHandle scm(OpenSCManagerW(nullptr, nullptr, SC_MANAGER_ALL_ACCESS));
    if (!scm) {
        printError("OpenSCManager (administrator rights required)");
        return 2;
    }
    ScHandle svc(OpenServiceW(scm, proto::ServiceName, SERVICE_ALL_ACCESS));
    if (svc) {
        stopService(svc);
        if (!DeleteService(svc)) {
            printError("DeleteService");
            return 3;
        }
    }
    configureFirewall(false);
    return 0;
}

int run(QCoreApplication &app, const std::function<std::function<void()>()> &setup)
{
    g_startedEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    g_stoppedEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);

    // The dispatcher blocks for the service's lifetime, so it gets its own
    // thread and the Qt event loop stays on the main thread.
    std::thread dispatcher([] {
        static wchar_t name[64];
        wcsncpy(name, proto::ServiceName, 63);
        SERVICE_TABLE_ENTRYW table[] = {{name, serviceMain}, {nullptr, nullptr}};
        if (!StartServiceCtrlDispatcherW(table)) {
            g_dispatcherFailed = true;
            SetEvent(g_startedEvent);
        }
    });
    WaitForSingleObject(g_startedEvent, INFINITE);
    if (g_dispatcherFailed) {
        dispatcher.join();
        qWarning("--service must be started by the Service Control Manager.");
        return 1;
    }

    std::function<void()> teardown = setup();
    const int rc = app.exec();
    if (teardown)
        teardown();
    SetEvent(g_stoppedEvent);
    dispatcher.join();
    return rc;
}

bool isLocalSystem()
{
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
        return false;
    BYTE buf[256];
    DWORD len = 0;
    bool system = false;
    if (GetTokenInformation(token, TokenUser, buf, sizeof buf, &len))
        system = IsWellKnownSid(reinterpret_cast<TOKEN_USER *>(buf)->User.Sid, WinLocalSystemSid);
    CloseHandle(token);
    return system;
}

QString dataDir()
{
    return QDir::fromNativeSeparators(qEnvironmentVariable("ProgramData", QStringLiteral("C:/ProgramData")))
        + QStringLiteral("/UzakMasaustu");
}

void ensureDataDir()
{
    const QString dir = dataDir();
    const std::wstring wdir = QDir::toNativeSeparators(dir).toStdWString();

    // SYSTEM and Administrators only: the settings hold the password key.
    PSECURITY_DESCRIPTOR sd = nullptr;
    if (ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:P(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)", SDDL_REVISION_1,
                                                             &sd, nullptr)) {
        SECURITY_ATTRIBUTES sa{sizeof sa, sd, FALSE};
        if (!CreateDirectoryW(wdir.c_str(), &sa) && GetLastError() == ERROR_ALREADY_EXISTS) {
            BOOL present = FALSE, defaulted = FALSE;
            PACL dacl = nullptr;
            if (GetSecurityDescriptorDacl(sd, &present, &dacl, &defaulted) && present)
                SetNamedSecurityInfoW(const_cast<LPWSTR>(wdir.c_str()), SE_FILE_OBJECT,
                                      DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION, nullptr,
                                      nullptr, dacl, nullptr);
        }
        LocalFree(sd);
    }
}

void installFileLogger(const QString &name)
{
    ensureDataDir();
    g_logPath = dataDir() + QLatin1Char('/') + name + QStringLiteral(".log");
    qInstallMessageHandler(fileMessageHandler);
}

} // namespace winsvc
