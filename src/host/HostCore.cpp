#include "HostCore.h"
#include "Auth.h"
#include "Discovery.h"
#include "Identity.h"
#include "MediaEndpoint.h"
#include "MessageChannel.h"

#include <QDateTime>
#include <QRandomGenerator>
#include <QSettings>
#include <QSslConfiguration>
#include <QSslServer>
#include <QSslSocket>
#include <QSysInfo>

namespace {
constexpr int MaxFailuresBeforeNewPin = 5;
constexpr int AuthTimeoutMs = 120'000;
// Global lockout against password guessing across connections.
constexpr int LockoutFailures = 10;
constexpr qint64 LockoutWindowMs = 10 * 60 * 1000;
constexpr qint64 CongestedBytes = 1024 * 1024;
} // namespace

HostCore::HostCore(MediaEndpoint *media, QSettings *settings, QObject *parent)
    : QObject(parent)
    , m_media(media)
    , m_settings(settings)
    , m_announcer(new DiscoveryAnnouncer(this))
{
    m_allowControl = m_settings->value(QStringLiteral("allowControl"), true).toBool();
    m_lanOnly = m_settings->value(QStringLiteral("lanOnly"), true).toBool();
    m_salt = m_settings->value(QStringLiteral("authSalt")).toByteArray();
    if (m_salt.size() != 16) {
        m_salt = auth::randomBytes(16);
        m_settings->setValue(QStringLiteral("authSalt"), m_salt);
    }
    m_passwordKey = m_settings->value(QStringLiteral("passwordKey")).toByteArray();

    m_authTimer.setSingleShot(true);
    m_authTimer.setInterval(AuthTimeoutMs);
    connect(&m_authTimer, &QTimer::timeout, this, [this] {
        if (m_status == Authenticating && m_channel)
            m_channel->close();
    });

    connect(m_media, &MediaEndpoint::toViewer, this, &HostCore::forwardToViewer);
    connect(m_media, &MediaEndpoint::errorOccurred, this,
            [this](const QString &msg) { setError(tr("Screen capture: %1").arg(msg)); });
    regeneratePin();
}

HostCore::~HostCore()
{
    if (m_media)
        m_media->stop();
    if (m_channel)
        m_channel->disconnect(this);
}

bool HostCore::wantEnabled() const
{
    return m_settings->value(QStringLiteral("enabled"), false).toBool();
}

QVariantMap HostCore::snapshot() const
{
    return {{QStringLiteral("enabled"), enabled()},
            {QStringLiteral("status"), int(m_status)},
            {QStringLiteral("pin"), m_pin.left(3) + QLatin1Char(' ') + m_pin.mid(3)},
            {QStringLiteral("port"), m_server && m_server->isListening() ? int(m_server->serverPort()) : 0},
            {QStringLiteral("hostName"), QSysInfo::machineHostName()},
            {QStringLiteral("fingerprint"), m_fingerprint},
            {QStringLiteral("viewerName"), m_viewerName},
            {QStringLiteral("viewerAddress"), m_viewerAddress},
            {QStringLiteral("allowControl"), m_allowControl},
            {QStringLiteral("lanOnly"), m_lanOnly},
            {QStringLiteral("hasPassword"), !m_passwordKey.isEmpty()},
            {QStringLiteral("encoderName"), m_encoderName},
            {QStringLiteral("error"), m_error}};
}

bool HostCore::isLanAddress(const QHostAddress &address)
{
    bool isV4 = false;
    const quint32 v4 = address.toIPv4Address(&isV4);
    const QHostAddress a = isV4 ? QHostAddress(v4) : address;
    if (a.isLoopback() || a.isLinkLocal() || a.isPrivateUse())
        return true;
    // 100.64.0.0/10: carrier-grade NAT, also used by Tailscale and similar VPNs.
    if (isV4 && (v4 & 0xFFC00000u) == 0x64400000u)
        return true;
    return false;
}

void HostCore::setStatus(Status s)
{
    if (s == m_status)
        return;
    const bool wasConnected = m_status == Connected;
    m_status = s;
    emit changed();
    if (wasConnected != (s == Connected))
        emit viewerConnectedChanged(s == Connected);
}

void HostCore::setError(const QString &e)
{
    if (e == m_error)
        return;
    m_error = e;
    emit changed();
}

void HostCore::setAllowControl(bool allow)
{
    if (allow == m_allowControl)
        return;
    m_allowControl = allow;
    m_settings->setValue(QStringLiteral("allowControl"), allow);
    emit changed();
}

void HostCore::setLanOnly(bool lanOnly)
{
    if (lanOnly == m_lanOnly)
        return;
    m_lanOnly = lanOnly;
    m_settings->setValue(QStringLiteral("lanOnly"), lanOnly);
    emit changed();
}

void HostCore::setPassword(const QString &password)
{
    m_passwordKey = password.isEmpty() ? QByteArray() : auth::deriveKey(password, m_salt);
    if (m_passwordKey.isEmpty())
        m_settings->remove(QStringLiteral("passwordKey"));
    else
        m_settings->setValue(QStringLiteral("passwordKey"), m_passwordKey);
    m_settings->sync();
    emit changed();
}

void HostCore::regeneratePin()
{
    m_pin = QStringLiteral("%1").arg(QRandomGenerator::system()->bounded(1'000'000), 6, 10, QLatin1Char('0'));
    m_pinKey = auth::deriveKey(m_pin, m_salt);
    m_failuresSincePin = 0;
    emit changed();
}

void HostCore::setEnabled(bool on)
{
    m_settings->setValue(QStringLiteral("enabled"), on);
    if (on == enabled())
        return;

    if (!on) {
        m_announcer->stop();
        if (m_channel)
            m_channel->close();
        onChannelClosed();
        if (m_server) {
            m_server->close();
            m_server->deleteLater();
            m_server = nullptr;
        }
        setError({});
        setStatus(Off);
        return;
    }

    if (m_cert.isNull()) {
        QString err;
        if (!Identity::load(&m_cert, &m_key, &err)) {
            setError(tr("Could not create the security certificate: %1").arg(err));
            return;
        }
        m_fingerprint = Identity::fingerprintText(m_cert);
        m_fingerprintRaw = Identity::fingerprint(m_cert);
    }

    m_server = new QSslServer(this);
    QSslConfiguration conf = QSslConfiguration::defaultConfiguration();
    conf.setLocalCertificate(m_cert);
    conf.setPrivateKey(m_key);
    conf.setProtocol(QSsl::TlsV1_2OrLater);
    conf.setPeerVerifyMode(QSslSocket::VerifyNone);
    m_server->setSslConfiguration(conf);
    m_server->setHandshakeTimeout(10'000);
    connect(m_server, &QSslServer::pendingConnectionAvailable, this, &HostCore::onPendingConnection);
    connect(m_server, &QSslServer::errorOccurred, this, [](QSslSocket *s, QAbstractSocket::SocketError) {
        qWarning("TLS handshake with %s failed: %s", qPrintable(s->peerAddress().toString()),
                 qPrintable(s->errorString()));
    });

    bool listening = false;
    for (quint16 p = proto::DefaultTcpPort; p < proto::DefaultTcpPort + 10 && !listening; ++p)
        listening = m_server->listen(QHostAddress::Any, p);
    if (!listening) {
        setError(tr("Could not open a network port: %1").arg(m_server->errorString()));
        m_server->deleteLater();
        m_server = nullptr;
        return;
    }
    setError({});
    m_announcer->start(QSysInfo::machineHostName(), quint16(m_server->serverPort()), m_fingerprint);
    setStatus(Waiting);
}

void HostCore::onPendingConnection()
{
    while (m_server && m_server->hasPendingConnections()) {
        auto *socket = qobject_cast<QSslSocket *>(m_server->nextPendingConnection());
        if (!socket)
            continue;
        auto *channel = new MessageChannel(socket, this);
        const char *reject = nullptr;
        if (m_lanOnly && !isLanAddress(socket->peerAddress()))
            reject = proto::ReasonLanOnly;
        else if (m_channel)
            reject = proto::ReasonBusy; // one viewer at a time
        if (reject) {
            channel->sendPacked(proto::Msg::AuthResult, false, QString::fromLatin1(reject));
            channel->close();
            channel->deleteLater();
            continue;
        }
        m_channel = channel;
        m_attemptsOnConnection = 0;
        m_viewerName.clear();
        m_viewerAddress = channel->peerAddress();
        connect(channel, &MessageChannel::messageReceived, this, &HostCore::onMessage);
        connect(channel, &MessageChannel::closed, this, &HostCore::onChannelClosed);
        connect(channel, &MessageChannel::bytesFlushed, this, [this] {
            updateCongestion();
            emit viewerFlushed();
        });
        m_authTimer.start();
        setStatus(Authenticating);
    }
}

void HostCore::sendChallenge()
{
    if (!m_channel)
        return;
    m_nonce = auth::randomBytes(32);
    m_channel->sendPacked(proto::Msg::Challenge, m_nonce, QSysInfo::machineHostName(), m_salt);
}

bool HostCore::lockedOut()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    m_recentFailures.removeIf([now](qint64 t) { return now - t > LockoutWindowMs; });
    return m_recentFailures.size() >= LockoutFailures;
}

void HostCore::onAuthResponse(const QByteArray &proof)
{
    const QByteArray nonce = m_nonce;
    m_nonce.clear(); // one response per challenge
    if (lockedOut()) {
        m_channel->sendPacked(proto::Msg::AuthResult, false, QString::fromLatin1(proto::ReasonLocked));
        m_channel->close();
        return;
    }

    bool ok = auth::constantTimeEqual(proof, auth::proof(m_pinKey, nonce, m_fingerprintRaw));
    if (!ok && !m_passwordKey.isEmpty())
        ok = auth::constantTimeEqual(proof, auth::proof(m_passwordKey, nonce, m_fingerprintRaw));

    if (ok) {
        m_authTimer.stop();
        m_channel->sendPacked(proto::Msg::AuthResult, true, QString());
        m_congested = false;
        setStatus(Connected);
        m_media->setCongested(false);
        m_media->start();
        return;
    }

    ++m_attemptsOnConnection;
    ++m_failuresSincePin;
    m_recentFailures << QDateTime::currentMSecsSinceEpoch();
    if (m_failuresSincePin >= MaxFailuresBeforeNewPin) {
        regeneratePin();
        m_channel->sendPacked(proto::Msg::AuthResult, false, QString::fromLatin1(proto::ReasonTooManyAttempts));
        m_channel->close();
        return;
    }
    m_channel->sendPacked(proto::Msg::AuthResult, false, QString::fromLatin1(proto::ReasonWrongPin));
    if (m_attemptsOnConnection >= proto::MaxPinAttemptsPerConnection) {
        m_channel->close();
        return;
    }
    // Slow down guessing.
    QTimer::singleShot(1000 * m_attemptsOnConnection, this, [this] {
        if (m_status == Authenticating)
            sendChallenge();
    });
}

void HostCore::onMessage(proto::Msg type, const QByteArray &payload)
{
    if (m_status == Authenticating) {
        QDataStream in(payload);
        proto::prepare(in);
        if (type == proto::Msg::Hello) {
            quint32 version = 0;
            QString name;
            in >> version >> name;
            if (version != proto::Version) {
                m_channel->sendPacked(proto::Msg::AuthResult, false, QString::fromLatin1(proto::ReasonVersion));
                m_channel->close();
                return;
            }
            m_viewerName = name.left(64);
            emit changed();
            sendChallenge();
        } else if (type == proto::Msg::AuthResponse && !m_nonce.isEmpty()) {
            QByteArray proof;
            in >> proof;
            onAuthResponse(proof);
        }
        return;
    }

    if (m_status != Connected)
        return;

    switch (type) {
    case proto::Msg::FileBegin:
    case proto::Msg::FileChunk:
    case proto::Msg::FileEnd:
    case proto::Msg::FileAbort:
    case proto::Msg::FileReject:
        emit fileMessage(type, payload);
        break;
    case proto::Msg::RequestKeyFrame:
    case proto::Msg::SelectMonitor:
        m_media->handleViewerMessage(type, payload);
        break;
    case proto::Msg::MouseMove:
    case proto::Msg::MouseButton:
    case proto::Msg::MouseWheel:
    case proto::Msg::Key:
        if (m_allowControl)
            m_media->handleViewerMessage(type, payload);
        break;
    case proto::Msg::SecureAttention:
        if (m_allowControl && !m_media->secureAttention())
            qWarning("Ctrl+Alt+Del is only available when the background service is installed.");
        break;
    default:
        break;
    }
}

void HostCore::forwardToViewer(proto::Msg type, const QByteArray &payload)
{
    if (!m_channel || m_status != Connected)
        return;
    if (type == proto::Msg::VideoFormat) {
        QDataStream in(payload);
        proto::prepare(in);
        qint32 w, h;
        QString encoder;
        in >> w >> h >> encoder;
        if (encoder != m_encoderName) {
            m_encoderName = encoder;
            emit changed();
        }
        setError({});
    }
    m_channel->send(type, payload);
    if (type == proto::Msg::VideoFrame)
        updateCongestion();
}

void HostCore::sendToViewer(proto::Msg type, const QByteArray &payload)
{
    if (m_channel && m_status == Connected)
        m_channel->send(type, payload);
}

qint64 HostCore::viewerPendingBytes() const
{
    return m_channel ? m_channel->pendingBytes() : 0;
}

void HostCore::updateCongestion()
{
    const bool congested = m_channel && m_channel->pendingBytes() > CongestedBytes;
    if (congested != m_congested) {
        m_congested = congested;
        m_media->setCongested(congested);
    }
}

void HostCore::onChannelClosed()
{
    m_authTimer.stop();
    if (m_media)
        m_media->stop();
    if (m_channel) {
        m_channel->disconnect(this);
        m_channel->deleteLater();
        m_channel = nullptr;
    }
    m_viewerName.clear();
    m_viewerAddress.clear();
    m_nonce.clear();
    m_encoderName.clear();
    if (m_status == Authenticating || m_status == Connected)
        setStatus(Waiting);
    else
        emit changed();
}

void HostCore::disconnectViewer()
{
    if (m_channel)
        m_channel->close();
}
