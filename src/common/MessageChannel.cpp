#include "MessageChannel.h"

#include <QTimer>
#include <QtEndian>

MessageChannel::MessageChannel(QSslSocket *socket, QObject *parent)
    : QObject(parent)
    , m_ssl(socket)
{
    socket->setParent(this);
    socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
    socket->setSocketOption(QAbstractSocket::KeepAliveOption, 1);
    connect(socket, &QSslSocket::readyRead, this, &MessageChannel::onReadyRead);
    connect(socket, &QSslSocket::bytesWritten, this, &MessageChannel::bytesFlushed);
    connect(socket, &QSslSocket::encryptedBytesWritten, this, &MessageChannel::bytesFlushed);
    connect(socket, &QSslSocket::disconnected, this, [this] { finish(tr("The connection was closed.")); });
    connect(socket, &QSslSocket::errorOccurred, this, [this](QAbstractSocket::SocketError err) {
        if (err == QAbstractSocket::RemoteHostClosedError)
            finish(tr("The connection was closed."));
        else
            finish(m_ssl ? m_ssl->errorString() : QString());
    });
    if (socket->bytesAvailable() > 0)
        QMetaObject::invokeMethod(this, &MessageChannel::onReadyRead, Qt::QueuedConnection);
}

MessageChannel::MessageChannel(QLocalSocket *socket, QObject *parent)
    : QObject(parent)
    , m_local(socket)
{
    socket->setParent(this);
    // Bounded read buffer so setPaused() really applies back-pressure.
    socket->setReadBufferSize(4 * 1024 * 1024);
    connect(socket, &QLocalSocket::readyRead, this, &MessageChannel::onReadyRead);
    connect(socket, &QLocalSocket::bytesWritten, this, &MessageChannel::bytesFlushed);
    connect(socket, &QLocalSocket::disconnected, this, [this] { finish(tr("The connection was closed.")); });
    connect(socket, &QLocalSocket::errorOccurred, this, [this](QLocalSocket::LocalSocketError err) {
        if (err == QLocalSocket::PeerClosedError)
            finish(tr("The connection was closed."));
        else
            finish(m_local ? m_local->errorString() : QString());
    });
    if (socket->bytesAvailable() > 0)
        QMetaObject::invokeMethod(this, &MessageChannel::onReadyRead, Qt::QueuedConnection);
}

MessageChannel::~MessageChannel()
{
    if (m_local) {
        m_local->disconnect(this);
        if (m_local->state() == QLocalSocket::ClosingState) {
            QLocalSocket *s = m_local;
            s->setParent(nullptr);
            connect(s, &QLocalSocket::disconnected, s, &QObject::deleteLater);
            QTimer::singleShot(5000, s, &QObject::deleteLater);
        } else {
            m_local->abort();
        }
    }
    if (m_ssl) {
        m_ssl->disconnect(this);
        if (m_ssl->state() == QAbstractSocket::ClosingState) {
            // Let a graceful close finish flushing (e.g. a final AuthResult).
            QSslSocket *s = m_ssl;
            s->setParent(nullptr);
            connect(s, &QSslSocket::disconnected, s, &QObject::deleteLater);
            QTimer::singleShot(5000, s, &QObject::deleteLater);
        } else {
            m_ssl->abort();
        }
    }
}

QIODevice *MessageChannel::device() const
{
    if (m_ssl)
        return m_ssl;
    return m_local;
}

void MessageChannel::send(proto::Msg type, const QByteArray &payload)
{
    QIODevice *dev = device();
    if (m_closed || !dev)
        return;
    char header[5];
    qToBigEndian<quint32>(quint32(payload.size() + 1), header);
    header[4] = char(type);
    dev->write(header, sizeof header);
    if (!payload.isEmpty())
        dev->write(payload);
}

qint64 MessageChannel::pendingBytes() const
{
    if (m_ssl)
        return m_ssl->bytesToWrite() + m_ssl->encryptedBytesToWrite();
    if (m_local)
        return m_local->bytesToWrite();
    return 0;
}

QString MessageChannel::peerAddress() const
{
    if (!m_ssl)
        return QStringLiteral("local");
    const QHostAddress addr = m_ssl->peerAddress();
    bool ok = false;
    const QHostAddress v4(addr.toIPv4Address(&ok));
    return ok ? v4.toString() : addr.toString();
}

void MessageChannel::setPaused(bool paused)
{
    if (paused == m_paused)
        return;
    m_paused = paused;
    if (!paused)
        QMetaObject::invokeMethod(this, &MessageChannel::onReadyRead, Qt::QueuedConnection);
}

void MessageChannel::close(const QString &reason)
{
    if (m_closed)
        return;
    if (m_ssl)
        m_ssl->disconnectFromHost(); // flushes pending writes first
    if (m_local)
        m_local->disconnectFromServer();
    finish(reason);
}

void MessageChannel::finish(const QString &reason)
{
    if (m_closed)
        return;
    m_closed = true;
    emit closed(reason);
}

void MessageChannel::onReadyRead()
{
    QIODevice *dev = device();
    if (!dev || m_paused)
        return;
    m_buffer.append(dev->readAll());

    while (!m_closed && !m_paused) {
        const qsizetype avail = m_buffer.size() - m_offset;
        if (avail < 4)
            break;
        const quint32 len = qFromBigEndian<quint32>(m_buffer.constData() + m_offset);
        if (len == 0 || len > proto::MaxMessageSize) {
            if (m_ssl)
                m_ssl->abort();
            if (m_local)
                m_local->abort();
            finish(tr("Protocol error."));
            return;
        }
        if (avail < qsizetype(4 + len))
            break;
        const auto type = proto::Msg(quint8(m_buffer.at(m_offset + 4)));
        const QByteArray payload = m_buffer.mid(m_offset + 5, len - 1);
        m_offset += 4 + len;
        QPointer<MessageChannel> guard(this);
        emit messageReceived(type, payload);
        if (!guard)
            return;
    }

    if (m_offset > 0) {
        m_buffer.remove(0, m_offset);
        m_offset = 0;
    }
}
