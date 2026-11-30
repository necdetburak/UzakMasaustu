#pragma once

#include <QByteArray>
#include <QString>

// Secret handling shared by viewer and host.
//
// The viewer cannot know whether the user typed the one-time PIN or the
// permanent password, so both go through the same derivation:
//   key   = PBKDF2-SHA256(normalize(secret), hostSalt)
//   proof = HMAC-SHA256(key, nonce || sha256(hostCertificate))
// Binding the certificate fingerprint into the proof means a proof made
// for a man-in-the-middle's certificate is useless against the real host.
namespace auth {

// PINs are typed as "123 456"; spaces are dropped when the secret is
// only digits and spaces. Passwords are used verbatim.
QString normalize(const QString &secret);
QByteArray deriveKey(const QString &secret, const QByteArray &salt);
QByteArray proof(const QByteArray &key, const QByteArray &nonce, const QByteArray &fingerprint);
bool constantTimeEqual(const QByteArray &a, const QByteArray &b);
QByteArray randomBytes(int n);

} // namespace auth
