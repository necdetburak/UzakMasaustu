#pragma once

#include "Protocol.h"

#include <QLocalSocket>
#include <QObject>
#include <QPointer>
#include <QSslSocket>

// Length-prefixed message framing on top of an encrypted QSslSocket
// (network) or a QLocalSocket (named pipe between local processes).
class MessageChannel : public QObject
{
    Q_OBJECT
public:
    // Both constructors take ownership of the socket.
    explicit MessageChannel(QSslSocket *socket, QObject *parent = nullptr);
    explicit MessageChannel(QLocalSocket *socket, QObject *parent = nullptr);
    ~MessageChannel() override;

    void send(proto::Msg type, const QByteArray &payload = {});
    template<typename... Args>
    void sendPacked(proto::Msg type, const Args &...args) { send(type, proto::pack(args...)); }

    // Bytes still queued for the peer (plain + encrypted).
    qint64 pendingBytes() const;
    QSslSocket *sslSocket() const { return m_ssl; }
    QLocalSocket *localSocket() const { return m_local; }
    QString peerAddress() const;
    bool isOpen() const { return !m_closed; }

    // While paused no data is read, so the peer's writes back up
    // (used to throttle a relay when its other side is congested).
    void setPaused(bool paused);

    // Flushes queued data and closes. closed() is emitted once.
    void close(const QString &reason = {});

signals:
    void messageReceived(proto::Msg type, const QByteArray &payload);
    void bytesFlushed();
    void closed(const QString &reason);

private:
    void onReadyRead();
    void finish(const QString &reason);
    QIODevice *device() const;

    QPointer<QSslSocket> m_ssl;
    QPointer<QLocalSocket> m_local;
    QByteArray m_buffer;
    qsizetype m_offset = 0;
    bool m_closed = false;
    bool m_paused = false;
};
