#pragma once

#include <QDateTime>
#include <QObject>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantList>

class QUdpSocket;

// Periodically broadcasts "this machine accepts connections" on the LAN.
class DiscoveryAnnouncer : public QObject
{
    Q_OBJECT
public:
    explicit DiscoveryAnnouncer(QObject *parent = nullptr);
    void start(const QString &name, quint16 port, const QString &fingerprint);
    void stop();

private:
    void announce();

    QUdpSocket *m_socket;
    QTimer m_timer;
    QByteArray m_datagram;
};

// Listens for announcements and exposes the list of hosts to QML.
class DiscoveryBrowser : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Discovery)
    QML_SINGLETON
    Q_PROPERTY(QVariantList hosts READ hosts NOTIFY hostsChanged)
    Q_PROPERTY(bool listening READ listening NOTIFY listeningChanged)
public:
    explicit DiscoveryBrowser(QObject *parent = nullptr);

    QVariantList hosts() const;
    bool listening() const { return m_listening; }

signals:
    void hostsChanged();
    void listeningChanged();

private:
    struct Entry {
        QString name;
        QString address;
        quint16 port = 0;
        QString fingerprint;
        qint64 lastSeen = 0;
    };
    void onReadyRead();
    void prune();

    QUdpSocket *m_socket;
    QTimer m_pruneTimer;
    QList<Entry> m_entries;
    bool m_listening = false;
};
