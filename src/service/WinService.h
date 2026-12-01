#pragma once

#include <QString>
#include <functional>

class QCoreApplication;

// Windows service plumbing: install/uninstall, run under the SCM, paths.
namespace winsvc {

bool isInstalled();
// True if the service is running; optionally returns its process id.
bool isRunning(unsigned long *pid = nullptr);

// Start/stop the installed service. Allowed for signed-in users without
// elevation (install() grants that). Don't wait for the state change.
bool start();
bool stop();

// Both require administrator rights. Return a process exit code.
int install();
int uninstall();

// Runs `app` as the service: reports status to the SCM and quits the
// event loop on stop. `setup` is called once the SCM accepted us and must
// return the object tree to destroy before reporting SERVICE_STOPPED.
int run(QCoreApplication &app, const std::function<std::function<void()>()> &setup);

// True when this process runs as LocalSystem.
bool isLocalSystem();

// C:/ProgramData/UzakMasaustu (path only, no side effects).
QString dataDir();
// Creates dataDir() accessible to SYSTEM and Administrators only.
void ensureDataDir();

// Routes qDebug/qWarning to <dataDir>/<name>.log.
void installFileLogger(const QString &name);

} // namespace winsvc
