#pragma once

#include "Protocol.h"

#include <QObject>
#include <QPointer>

#include <QSslSocket>

// Length-prefixed message framing on top of an encrypted QSslSocket.
class MessageChannel : public QObject
{
    Q_OBJECT
public:
    // Takes ownership of the socket.
    explicit MessageChannel(QSslSocket *socket, QObject *parent = nullptr);
    ~MessageChannel() override;

    void send(proto::Msg type, const QByteArray &payload = {});
    template<typename... Args>
    void sendPacked(proto::Msg type, const Args &...args) { send(type, proto::pack(args...)); }

    // Plain + encrypted bytes still queued for the network.
    qint64 pendingBytes() const;
    QSslSocket *socket() const { return m_socket; }
    QString peerAddress() const;
    bool isOpen() const { return !m_closed; }

    // Flushes queued data and closes. closed() is emitted once.
    void close(const QString &reason = {});

signals:
    void messageReceived(proto::Msg type, const QByteArray &payload);
    void bytesFlushed();
    void closed(const QString &reason);

private:
    void onReadyRead();
    void finish(const QString &reason);

    QPointer<QSslSocket> m_socket;
    QByteArray m_buffer;
    qsizetype m_offset = 0;
    bool m_closed = false;
};
