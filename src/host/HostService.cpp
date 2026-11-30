#include "HostService.h"
#include "Discovery.h"
#include "Identity.h"
#include "MessageChannel.h"
#include "StreamWorker.h"

#include <QMessageAuthenticationCode>
#include <QNetworkInterface>
#include <QRandomGenerator>
#include <QSslConfiguration>
#include <QSslServer>
#include <QSslSocket>
#include <QSysInfo>

namespace {
constexpr int MaxFailuresBeforeNewPin = 5;
constexpr int AuthTimeoutMs = 120'000;

QByteArray randomBytes(int n)
{
    QByteArray b(n, Qt::Uninitialized);
    QRandomGenerator::system()->fillRange(reinterpret_cast<quint32 *>(b.data()), n / 4);
    return b;
}
} // namespace

HostService::HostService(QObject *parent)
    : QObject(parent)
    , m_announcer(new DiscoveryAnnouncer(this))
    , m_transfers(new FileTransfer(this))
{
    m_authTimer.setSingleShot(true);
    m_authTimer.setInterval(AuthTimeoutMs);
    connect(&m_authTimer, &QTimer::timeout, this, [this] {
        if (m_status == Authenticating && m_channel)
            m_channel->close();
    });
    regeneratePin();
}

HostService::~HostService()
{
    stopStreaming();
    if (m_channel)
        m_channel->disconnect(this);
}

QString HostService::pin() const
{
    return m_pin.left(3) + QLatin1Char(' ') + m_pin.mid(3);
}

int HostService::port() const
{
    return m_server && m_server->isListening() ? m_server->serverPort() : 0;
}

QString HostService::hostName() const
{
    return QSysInfo::machineHostName();
}

QStringList HostService::addresses() const
{
    QStringList list;
    if (!enabled())
        return list;
    const auto ifaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface &iface : ifaces) {
        const auto f = iface.flags();
        if (!(f & QNetworkInterface::IsUp) || !(f & QNetworkInterface::IsRunning) || (f & QNetworkInterface::IsLoopBack))
            continue;
        for (const QNetworkAddressEntry &e : iface.addressEntries()) {
            if (e.ip().protocol() == QAbstractSocket::IPv4Protocol && !e.ip().isLinkLocal())
                list << e.ip().toString();
        }
    }
    return list;
}

QString HostService::viewerAddress() const
{
    return m_channel ? m_channel->peerAddress() : QString();
}

void HostService::setAllowControl(bool allow)
{
    if (allow == m_allowControl)
        return;
    m_allowControl = allow;
    if (!allow)
        m_input.releaseAll();
    emit allowControlChanged();
}

void HostService::setStatus(Status s)
{
    if (s == m_status)
        return;
    const bool wasEnabled = enabled();
    m_status = s;
    emit statusChanged();
    if (wasEnabled != enabled())
        emit enabledChanged();
}

void HostService::setError(const QString &e)
{
    if (e == m_error)
        return;
    m_error = e;
    emit errorStringChanged();
}

void HostService::regeneratePin()
{
    m_pin = QStringLiteral("%1").arg(QRandomGenerator::system()->bounded(1'000'000), 6, 10, QLatin1Char('0'));
    m_failedTotal = 0;
    emit pinChanged();
}

void HostService::setEnabled(bool on)
{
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
    }

    m_server = new QSslServer(this);
    QSslConfiguration conf = QSslConfiguration::defaultConfiguration();
    conf.setLocalCertificate(m_cert);
    conf.setPrivateKey(m_key);
    conf.setProtocol(QSsl::TlsV1_2OrLater);
    conf.setPeerVerifyMode(QSslSocket::VerifyNone);
    m_server->setSslConfiguration(conf);
    m_server->setHandshakeTimeout(10'000);
    connect(m_server, &QSslServer::pendingConnectionAvailable, this, &HostService::onPendingConnection);
    connect(m_server, &QSslServer::errorOccurred, this, [this](QSslSocket *s, QAbstractSocket::SocketError) {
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
    m_announcer->start(hostName(), quint16(m_server->serverPort()), m_fingerprint);
    setStatus(Waiting);
}

void HostService::onPendingConnection()
{
    while (m_server && m_server->hasPendingConnections()) {
        auto *socket = qobject_cast<QSslSocket *>(m_server->nextPendingConnection());
        if (!socket)
            continue;
        auto *channel = new MessageChannel(socket, this);
        if (m_channel) {
            // One viewer at a time.
            channel->sendPacked(proto::Msg::AuthResult, false, QString::fromLatin1(proto::ReasonBusy));
            channel->close();
            channel->deleteLater();
            continue;
        }
        m_channel = channel;
        m_attemptsOnConnection = 0;
        m_viewerName.clear();
        connect(channel, &MessageChannel::messageReceived, this, &HostService::onMessage);
        connect(channel, &MessageChannel::closed, this, &HostService::onChannelClosed);
        connect(channel, &MessageChannel::bytesFlushed, this, &HostService::updateBacklog);
        m_authTimer.start();
        setStatus(Authenticating);
    }
}

void HostService::sendChallenge()
{
    if (!m_channel)
        return;
    m_nonce = randomBytes(32);
    m_channel->sendPacked(proto::Msg::Challenge, m_nonce, hostName());
}

void HostService::onMessage(proto::Msg type, const QByteArray &payload)
{
    QDataStream in(payload);
    proto::prepare(in);

    if (m_status == Authenticating) {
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
            emit statusChanged();
            sendChallenge();
        } else if (type == proto::Msg::AuthResponse && !m_nonce.isEmpty()) {
            QByteArray response;
            in >> response;
            const QByteArray expected = QMessageAuthenticationCode::hash(
                m_nonce + Identity::fingerprint(m_cert), m_pin.toUtf8(), QCryptographicHash::Sha256);
            m_nonce.clear(); // one response per challenge
            // Constant-time comparison.
            bool ok = response.size() == expected.size();
            int diff = 0;
            for (qsizetype i = 0; ok && i < expected.size(); ++i)
                diff |= response.at(i) ^ expected.at(i);
            ok = ok && diff == 0;

            if (ok) {
                m_authTimer.stop();
                m_channel->sendPacked(proto::Msg::AuthResult, true, QString());
                m_transfers->attach(m_channel);
                setStatus(Connected);
                startStreaming();
                return;
            }

            ++m_attemptsOnConnection;
            ++m_failedTotal;
            if (m_failedTotal >= MaxFailuresBeforeNewPin) {
                regeneratePin();
                m_channel->sendPacked(proto::Msg::AuthResult, false,
                                      QString::fromLatin1(proto::ReasonTooManyAttempts));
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
        return;
    }

    if (m_status != Connected)
        return;

    if (m_transfers->handleMessage(type, payload))
        return;

    switch (type) {
    case proto::Msg::RequestKeyFrame:
        if (m_worker)
            m_worker->requestKeyFrame();
        break;
    case proto::Msg::SelectMonitor: {
        qint32 index = 0;
        in >> index;
        if (m_worker && in.status() == QDataStream::Ok && index >= 0 && index < 16)
            m_worker->selectMonitor(index);
        break;
    }
    case proto::Msg::MouseMove: {
        quint16 x, y;
        in >> x >> y;
        if (m_allowControl && in.status() == QDataStream::Ok)
            m_input.mouseMove(x, y);
        break;
    }
    case proto::Msg::MouseButton: {
        quint8 b;
        bool down;
        in >> b >> down;
        if (m_allowControl && in.status() == QDataStream::Ok)
            m_input.mouseButton(b, down);
        break;
    }
    case proto::Msg::MouseWheel: {
        qint16 dx, dy;
        in >> dx >> dy;
        if (m_allowControl && in.status() == QDataStream::Ok)
            m_input.wheel(dx, dy);
        break;
    }
    case proto::Msg::Key: {
        quint32 vk, scan;
        bool down;
        in >> vk >> scan >> down;
        if (m_allowControl && in.status() == QDataStream::Ok)
            m_input.key(vk, scan, down);
        break;
    }
    default:
        break;
    }
}

void HostService::onChannelClosed()
{
    m_authTimer.stop();
    stopStreaming();
    m_input.releaseAll();
    m_transfers->detach();
    if (m_channel) {
        m_channel->disconnect(this);
        m_channel->deleteLater();
        m_channel = nullptr;
    }
    m_viewerName.clear();
    m_nonce.clear();
    if (m_encoderName.size()) {
        m_encoderName.clear();
        emit encoderNameChanged();
    }
    if (m_status == Authenticating || m_status == Connected)
        setStatus(Waiting);
}

void HostService::disconnectViewer()
{
    if (m_channel)
        m_channel->close();
}

void HostService::startStreaming()
{
    stopStreaming();
    m_worker = new StreamWorker(this);
    connect(m_worker, &StreamWorker::formatChanged, this,
            [this](int w, int h, const QString &encoder, const QRect &desktop) {
                m_input.setTargetRect(desktop);
                if (m_encoderName != encoder) {
                    m_encoderName = encoder;
                    emit encoderNameChanged();
                }
                if (m_channel)
                    m_channel->sendPacked(proto::Msg::VideoFormat, qint32(w), qint32(h), encoder);
            });
    connect(m_worker, &StreamWorker::monitorsChanged, this, [this](const QVariantList &monitors, int current) {
        if (m_channel)
            m_channel->sendPacked(proto::Msg::MonitorList, monitors, qint32(current));
    });
    connect(m_worker, &StreamWorker::packetReady, this, [this](const QByteArray &data, bool key, qint64 ts) {
        if (!m_channel)
            return;
        m_channel->sendPacked(proto::Msg::VideoFrame, quint8(key ? 1 : 0), ts, data);
        updateBacklog();
    });
    connect(m_worker, &StreamWorker::errorOccurred, this, [this](const QString &msg) {
        setError(tr("Screen capture: %1").arg(msg));
    });
    m_worker->start(QThread::HighPriority);
}

void HostService::stopStreaming()
{
    if (!m_worker)
        return;
    m_worker->disconnect(this);
    m_worker->stop();
    delete m_worker;
    m_worker = nullptr;
}

void HostService::updateBacklog()
{
    if (!m_channel)
        return;
    if (m_worker)
        m_worker->setBacklog(m_channel->pendingBytes());
    m_transfers->pump();
}
