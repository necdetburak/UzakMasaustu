#pragma once

#include <QByteArray>
#include <QString>

// Entry point for `--agent <pipe> <tokenHex>`: the helper process the
// service starts on the interactive desktop. Needs a QCoreApplication.
int runAgent(const QString &pipeName, const QByteArray &token);
