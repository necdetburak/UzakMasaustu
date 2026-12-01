#pragma once

#include <QString>

enum class SelfTestMode {
    InProcess, // capture inside this process
    Agent,     // capture in a separate `--agent` process (as the current user)
    Service,   // through the installed background service (SYSTEM agent)
};

// Headless loopback test: host + viewer in one process over 127.0.0.1.
// Exercises TLS identity, wrong-secret rejection, PIN/password auth,
// capture, H.264 encode/decode, monitor switching and file transfer.
// Writes a report to `reportPath` and returns the exit code.
int runSelfTest(const QString &reportPath, SelfTestMode mode);

// Lists local addresses and asks the router (UPnP) for the external one.
int runNetworkSelfTest(const QString &reportPath);
