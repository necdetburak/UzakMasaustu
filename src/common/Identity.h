#pragma once

#include <QSslCertificate>
#include <QSslKey>
#include <QString>

// Per-machine TLS identity: a self-signed RSA certificate generated with the
// Windows CNG/CryptoAPI on first use and stored DPAPI-protected in AppData.
class Identity
{
public:
    static bool load(QSslCertificate *cert, QSslKey *key, QString *error);

    // SHA-256 over the DER certificate.
    static QByteArray fingerprint(const QSslCertificate &cert);
    // Short human-comparable form, e.g. "AB12-CD34-EF56-7890".
    static QString fingerprintText(const QSslCertificate &cert);
};
