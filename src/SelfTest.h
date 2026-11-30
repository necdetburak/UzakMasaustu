#pragma once

#include <QString>

// Headless loopback test: host + viewer in one process over 127.0.0.1.
// Exercises TLS identity, PIN auth, capture, H.264 encode/decode and file
// transfer. Writes a report to `reportPath` and returns the exit code.
int runSelfTest(const QString &reportPath);
