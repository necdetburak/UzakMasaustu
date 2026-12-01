#include "ViewerSession.h"
#include "DecodeWorker.h"
#include "Auth.h"
#include "Identity.h"
#include "MessageChannel.h"

#include <QSslConfiguration>
#include <QSslSocket>
#include <QSysInfo>
#include <QUrl>

namespace {
constexpr int ConnectTimeoutMs = 10'000;
constexpr int MaxQueuedPackets = 90;
} // namespace

ViewerSession::ViewerSession(QObject *parent)
    : QObject(parent)
    , m_transfers(new FileTransfer(this))
{
    m_decoder = new DecodeWorker;
    m_decoder->moveToThread(&m_decodeThread);
    connect(&m_decodeThread, &QThread::finished, m_decoder, &QObject::deleteLater);
    connect(this, &ViewerSession::decodeRequested, m_decoder, &DecodeWorker::decode);
    connect(this, &ViewerSession::resetRequested, m_decoder, &DecodeWorker::reset);
    connect(m_decoder, &DecodeWorker::frameReady, this, [this](const QImage &img) {
        if (m_state != Connected)
            return;
        ++m_frameCount;
        emit frameReady(img);
    });
    connect(m_decoder, &DecodeWorker::decodeFailed, this, [this](const QString &msg) {
        qWarning("Decoder: %s", qPrintable(msg));
        requestKeyFrame();
    });
    m_decodeThread.setObjectName(QStringLiteral("H264Decode"));
    m_decodeThread.start();

    m_connectTimer.setSingleShot(true);
    m_connectTimer.setInterval(ConnectTimeoutMs);
    connect(&m_connectTimer, &QTimer::timeout, this, [this] {
        if (m_state == Connecting) {
            setError(tr("Connection timed out.") + QLatin1Char(' ') + unreachableHint());
            teardown();
        }
    });

    m_statsTimer.setInterval(1000);
    connect(&m_statsTimer, &QTimer::timeout, this, [this] {
        m_fps = m_frameCount;
        m_kbps = double(m_byteCount) * 8.0 / 1000.0;
        m_frameCount = 0;
        m_byteCount = 0;
        emit statsChanged();
    });
}

ViewerSession::~ViewerSession()
{
    teardown();
    m_decodeThread.quit();
    m_decodeThread.wait();
}

void ViewerSession::setState(State s)
{
    if (s == m_state)
        return;
    m_state = s;
    emit stateChanged();
}

void ViewerSession::setError(const QString &e)
{
    if (e == m_error)
        return;
    m_error = e;
    emit errorStringChanged();
}

void ViewerSession::clearError()
{
    setError({});
}

void ViewerSession::connectTo(const QString &address)
{
    teardown();
    setError({});

    // Parse host[:port] (also [v6]:port).
    const QUrl url = QUrl::fromUserInput(QStringLiteral("tcp://") + address.trimmed());
    const QString host = url.host();
    const int port = url.port(proto::DefaultTcpPort);
    if (host.isEmpty() || port <= 0 || port > 65535) {
        setError(tr("Invalid address."));
        return;
    }

    m_userClosed = false;
    m_hostAddress = port == proto::DefaultTcpPort ? host : QStringLiteral("%1:%2").arg(host).arg(port);
    m_hostName = host;
    m_fingerprint.clear();
    m_fingerprintRaw.clear();
    emit hostChanged();

    auto *socket = new QSslSocket(this);
    m_socket = socket;
    QSslConfiguration conf = QSslConfiguration::defaultConfiguration();
    conf.setProtocol(QSsl::TlsV1_2OrLater);
    // The host certificate is self-signed; identity is checked via the
    // fingerprint (shown to the user) bound into the PIN proof.
    conf.setPeerVerifyMode(QSslSocket::QueryPeer);
    socket->setSslConfiguration(conf);
    connect(socket, &QSslSocket::sslErrors, socket, [socket](const QList<QSslError> &) { socket->ignoreSslErrors(); });
    connect(socket, &QSslSocket::encrypted, this, &ViewerSession::onEncrypted);
    connect(socket, &QSslSocket::errorOccurred, this, [this, socket](QAbstractSocket::SocketError err) {
        if (m_socket != socket || m_channel)
            return;
        QString msg = tr("Could not connect: %1").arg(socket->errorString());
        if (err == QAbstractSocket::ConnectionRefusedError || err == QAbstractSocket::SocketTimeoutError
            || err == QAbstractSocket::NetworkError)
            msg += QLatin1Char(' ') + unreachableHint();
        else if (err == QAbstractSocket::HostNotFoundError)
            msg = tr("Computer \"%1\" was not found on the network. Try its IP address.").arg(m_hostName);
        setError(msg);
        teardown();
    });
    setState(Connecting);
    m_connectTimer.start();
    socket->connectToHostEncrypted(host, quint16(port));
}

void ViewerSession::onEncrypted()
{
    QSslSocket *socket = m_socket;
    if (!socket)
        return;
    const QSslCertificate peer = socket->peerCertificate();
    if (peer.isNull()) {
        setError(tr("The remote computer did not present a certificate."));
        teardown();
        return;
    }
    m_fingerprintRaw = Identity::fingerprint(peer);
    m_fingerprint = Identity::fingerprintText(peer);
    emit hostChanged();

    socket->disconnect(this);
    m_socket = nullptr;
    m_channel = new MessageChannel(socket, this);
    connect(m_channel, &MessageChannel::messageReceived, this, &ViewerSession::onMessage);
    connect(m_channel, &MessageChannel::closed, this, &ViewerSession::onClosed);
    connect(m_channel, &MessageChannel::bytesFlushed, m_transfers, &FileTransfer::pump);
    m_channel->sendPacked(proto::Msg::Hello, proto::Version, QSysInfo::machineHostName());
}

void ViewerSession::submitPin(const QString &pin)
{
    if (m_state != AwaitingPin || !m_channel || m_nonce.isEmpty())
        return;
    const QByteArray key = auth::deriveKey(pin, m_salt);
    const QByteArray proof = auth::proof(key, m_nonce, m_fingerprintRaw);
    m_nonce.clear();
    m_channel->sendPacked(proto::Msg::AuthResponse, proof);
    setError({});
    setState(Authenticating);
}

QString ViewerSession::reasonText(const QString &code) const
{
    if (code == QLatin1String(proto::ReasonWrongPin))
        return tr("Wrong PIN or password.");
    if (code == QLatin1String(proto::ReasonLanOnly))
        return tr("The remote computer only accepts connections from its local network.");
    if (code == QLatin1String(proto::ReasonLocked))
        return tr("Too many failed attempts. The remote computer is refusing logins for a while.");
    if (code == QLatin1String(proto::ReasonBusy))
        return tr("The remote computer already has an active connection.");
    if (code == QLatin1String(proto::ReasonTooManyAttempts))
        return tr("Too many wrong attempts. The remote computer generated a new PIN.");
    if (code == QLatin1String(proto::ReasonVersion))
        return tr("The remote computer runs an incompatible version.");
    return tr("Connection refused.");
}

void ViewerSession::onMessage(proto::Msg type, const QByteArray &payload)
{
    QDataStream in(payload);
    proto::prepare(in);

    switch (type) {
    case proto::Msg::Challenge: {
        QString name;
        in >> m_nonce >> name >> m_salt;
        if (!name.isEmpty()) {
            m_hostName = name.left(64);
            emit hostChanged();
        }
        m_connectTimer.stop();
        setState(AwaitingPin);
        return;
    }
    case proto::Msg::AuthResult: {
        bool ok = false;
        QString reason;
        in >> ok >> reason;
        if (ok) {
            m_transfers->attach(m_channel);
            m_frameCount = 0;
            m_byteCount = 0;
            m_statsTimer.start();
            setState(Connected);
        } else {
            setError(reasonText(reason));
            // The host either sends a new challenge or closes the connection.
            if (m_state == Authenticating)
                setState(Connecting);
        }
        return;
    }
    default:
        break;
    }

    if (m_state != Connected)
        return;
    if (m_transfers->handleMessage(type, payload))
        return;

    switch (type) {
    case proto::Msg::VideoFormat: {
        qint32 w, h;
        QString encoder;
        in >> w >> h >> encoder;
        if (w <= 0 || h <= 0 || w > 16384 || h > 16384)
            return;
        m_frameSize = QSize(w, h);
        m_encoderName = encoder;
        emit frameSizeChanged();
        emit resetRequested(w, h);
        break;
    }
    case proto::Msg::MonitorList: {
        QVariantList list;
        qint32 current = 0;
        in >> list >> current;
        if (in.status() != QDataStream::Ok)
            return;
        m_monitors = list;
        m_currentMonitor = current;
        emit monitorsChanged();
        break;
    }
    case proto::Msg::VideoFrame: {
        quint8 flags;
        qint64 ts;
        QByteArray data;
        in >> flags >> ts >> data;
        if (in.status() != QDataStream::Ok)
            return;
        m_byteCount += data.size();
        const bool key = flags & 1;
        if (m_decoder->queued() > MaxQueuedPackets && !key) {
            // Decoder can't keep up: skip until a keyframe resynchronizes.
            requestKeyFrame();
            return;
        }
        m_decoder->enqueued();
        emit decodeRequested(data, key, ts);
        break;
    }
    default:
        break;
    }
}

void ViewerSession::selectMonitor(int index)
{
    if (!m_channel || m_state != Connected || index < 0 || index >= m_monitors.size() || index == m_currentMonitor)
        return;
    m_channel->sendPacked(proto::Msg::SelectMonitor, qint32(index));
}

void ViewerSession::requestKeyFrame()
{
    if (!m_channel || m_state != Connected)
        return;
    if (m_keyRequestClock.isValid() && m_keyRequestClock.elapsed() < 1000)
        return;
    m_keyRequestClock.start();
    m_channel->send(proto::Msg::RequestKeyFrame);
}

void ViewerSession::onClosed(const QString &reason)
{
    const State previous = m_state;
    if (!m_userClosed && m_error.isEmpty()) {
        if (previous == Connected)
            setError(tr("The connection was closed by the remote computer."));
        else if (!reason.isEmpty())
            setError(reason);
    }
    teardown();
}

void ViewerSession::disconnectFromHost()
{
    m_userClosed = true;
    teardown();
}

void ViewerSession::teardown()
{
    m_connectTimer.stop();
    m_statsTimer.stop();
    m_transfers->detach();
    if (m_channel) {
        m_channel->disconnect(this);
        m_channel->close();
        m_channel->deleteLater();
        m_channel = nullptr;
    }
    if (m_socket) {
        m_socket->disconnect(this);
        m_socket->abort();
        m_socket->deleteLater();
        m_socket = nullptr;
    }
    m_nonce.clear();
    m_fps = 0;
    m_kbps = 0;
    emit statsChanged();
    if (m_frameSize.isValid()) {
        m_frameSize = QSize();
        emit frameSizeChanged();
    }
    if (!m_monitors.isEmpty()) {
        m_monitors.clear();
        m_currentMonitor = 0;
        emit monitorsChanged();
    }
    setState(Idle);
}

void ViewerSession::sendMouseMove(quint16 nx, quint16 ny)
{
    if (m_channel && m_state == Connected)
        m_channel->sendPacked(proto::Msg::MouseMove, nx, ny);
}

void ViewerSession::sendMouseButton(quint8 button, bool down)
{
    if (m_channel && m_state == Connected)
        m_channel->sendPacked(proto::Msg::MouseButton, button, down);
}

void ViewerSession::sendWheel(qint16 dx, qint16 dy)
{
    if (m_channel && m_state == Connected)
        m_channel->sendPacked(proto::Msg::MouseWheel, dx, dy);
}

void ViewerSession::sendCtrlAltDel()
{
    if (m_channel && m_state == Connected)
        m_channel->send(proto::Msg::SecureAttention);
}

void ViewerSession::sendKey(quint32 virtualKey, quint32 scanCode, bool down)
{
    if (m_channel && m_state == Connected)
        m_channel->sendPacked(proto::Msg::Key, virtualKey, scanCode, down);
}

QString ViewerSession::unreachableHint() const
{
    return tr("Check on the other computer that the app is open (sharing stops when it is closed) and "
              "\"Allow remote connections\" is on, and use the address shown there.");
}
