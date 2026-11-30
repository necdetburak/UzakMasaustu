#include "Auth.h"

#include <QCryptographicHash>
#include <QMessageAuthenticationCode>
#include <QPasswordDigestor>
#include <QRandomGenerator>
#include <QRegularExpression>

namespace auth {

namespace {
constexpr int Iterations = 60'000;
constexpr int KeyLength = 32;
} // namespace

QString normalize(const QString &secret)
{
    static const QRegularExpression pinLike(QStringLiteral("^[0-9 ]+$"));
    if (pinLike.match(secret).hasMatch()) {
        QString s = secret;
        s.remove(QLatin1Char(' '));
        return s;
    }
    return secret;
}

QByteArray deriveKey(const QString &secret, const QByteArray &salt)
{
    return QPasswordDigestor::deriveKeyPbkdf2(QCryptographicHash::Sha256, normalize(secret).toUtf8(), salt,
                                              Iterations, KeyLength);
}

QByteArray proof(const QByteArray &key, const QByteArray &nonce, const QByteArray &fingerprint)
{
    return QMessageAuthenticationCode::hash(nonce + fingerprint, key, QCryptographicHash::Sha256);
}

bool constantTimeEqual(const QByteArray &a, const QByteArray &b)
{
    if (a.size() != b.size() || a.isEmpty())
        return false;
    int diff = 0;
    for (qsizetype i = 0; i < a.size(); ++i)
        diff |= a.at(i) ^ b.at(i);
    return diff == 0;
}

QByteArray randomBytes(int n)
{
    QByteArray b(n, Qt::Uninitialized);
    for (int i = 0; i < n; ++i)
        b[i] = char(QRandomGenerator::system()->bounded(256));
    return b;
}

} // namespace auth
