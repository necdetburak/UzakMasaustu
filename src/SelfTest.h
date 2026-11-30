#pragma once

#include <QString>

// Headless loopback test: host + viewer in one process over 127.0.0.1.
// Exercises TLS identity, wrong-secret rejection, PIN/password auth,
// capture, H.264 encode/decode, monitor switching and file transfer.
// With useAgent the capture runs in a separate `--agent` process exactly
// as under the service (but as the current user). Writes a report to
// `reportPath` and returns the exit code.
int runSelfTest(const QString &reportPath, bool useAgent);
