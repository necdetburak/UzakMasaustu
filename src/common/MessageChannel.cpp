#include "MessageChannel.h"

#include <QSslSocket>
#include <QTimer>
#include <QtEndian>

MessageChannel::MessageChannel(QSslSocket *socket, QObject *parent)
    : QObject(parent)
    , m_socket(socket)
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
            finish(m_socket ? m_socket->errorString() : QString());
    });
    if (socket->bytesAvailable() > 0)
        QMetaObject::invokeMethod(this, &MessageChannel::onReadyRead, Qt::QueuedConnection);
}

MessageChannel::~MessageChannel()
{
    if (!m_socket)
        return;
    m_socket->disconnect(this);
    if (m_socket->state() == QAbstractSocket::ClosingState) {
        // Let a graceful close finish flushing (e.g. a final AuthResult).
        QSslSocket *s = m_socket;
        s->setParent(nullptr);
        connect(s, &QSslSocket::disconnected, s, &QObject::deleteLater);
        QTimer::singleShot(5000, s, &QObject::deleteLater);
    } else {
        m_socket->abort();
    }
}

void MessageChannel::send(proto::Msg type, const QByteArray &payload)
{
    if (m_closed || !m_socket)
        return;
    char header[5];
    qToBigEndian<quint32>(quint32(payload.size() + 1), header);
    header[4] = char(type);
    m_socket->write(header, sizeof header);
    if (!payload.isEmpty())
        m_socket->write(payload);
}

qint64 MessageChannel::pendingBytes() const
{
    if (!m_socket)
        return 0;
    return m_socket->bytesToWrite() + m_socket->encryptedBytesToWrite();
}

QString MessageChannel::peerAddress() const
{
    if (!m_socket)
        return {};
    QHostAddress addr = m_socket->peerAddress();
    bool ok = false;
    const QHostAddress v4(addr.toIPv4Address(&ok));
    return ok ? v4.toString() : addr.toString();
}

void MessageChannel::close(const QString &reason)
{
    if (m_closed)
        return;
    if (m_socket)
        m_socket->disconnectFromHost(); // flushes pending writes first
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
    if (!m_socket)
        return;
    m_buffer.append(m_socket->readAll());

    while (!m_closed) {
        const qsizetype avail = m_buffer.size() - m_offset;
        if (avail < 4)
            break;
        const quint32 len = qFromBigEndian<quint32>(m_buffer.constData() + m_offset);
        if (len == 0 || len > proto::MaxMessageSize) {
            m_socket->abort();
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
