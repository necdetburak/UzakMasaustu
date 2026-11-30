#pragma once

#include "Protocol.h"

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <functional>
#include <memory>

class MessageChannel;
class QFile;

// Bidirectional file transfer over an authenticated link (a viewer
// connection, or the background service relaying for the UI).
// Received files are saved to Downloads/UzakMasaustu.
class FileTransfer : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Owned by Host / Viewer")
    Q_PROPERTY(QVariantList items READ items NOTIFY itemsChanged)
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)
    Q_PROPERTY(QString downloadFolder READ downloadFolder CONSTANT)
public:
    enum Direction { Outgoing, Incoming };
    Q_ENUM(Direction)
    enum State { Queued, Running, Done, Failed };
    Q_ENUM(State)

    explicit FileTransfer(QObject *parent = nullptr);
    ~FileTransfer() override;

    struct Link {
        std::function<void(proto::Msg, const QByteArray &)> send;
        std::function<qint64()> pendingBytes;
    };
    void attach(const Link &link);
    void attach(MessageChannel *channel);
    void detach();
    // Returns true if the message belonged to file transfer.
    bool handleMessage(proto::Msg type, const QByteArray &payload);
    // Sends more data if the channel has room. Call when the socket drains.
    void pump();

    QVariantList items() const;
    bool available() const { return m_attached; }
    QString downloadFolder() const;

    Q_INVOKABLE void sendFiles(const QList<QUrl> &urls);
    Q_INVOKABLE void openDownloadFolder() const;
    Q_INVOKABLE void clearFinished();

signals:
    void itemsChanged();
    void availableChanged();

private:
    struct Item {
        quint32 id = 0; // local id for outgoing, remote id for incoming
        Direction direction = Outgoing;
        QString name;
        QString path;
        qint64 size = 0;
        qint64 transferred = 0;
        State state = Queued;
        QString error;
        std::unique_ptr<QFile> file;
    };
    Item *findIncoming(quint32 remoteId);
    Item *currentOutgoing();
    void fail(Item &item, const QString &error);
    void markDirty();

    Link m_link;
    bool m_attached = false;
    std::vector<std::unique_ptr<Item>> m_items;
    quint32 m_nextId = 1;
    QTimer m_notifyTimer;
};
