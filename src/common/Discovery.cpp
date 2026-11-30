#include "Discovery.h"
#include "Protocol.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkDatagram>
#include <QNetworkInterface>
#include <QUdpSocket>

namespace {
constexpr int AnnounceIntervalMs = 2000;
constexpr qint64 ExpireMs = 7000;
const QString AppTag = QStringLiteral("UzakMasaustu");
} // namespace

DiscoveryAnnouncer::DiscoveryAnnouncer(QObject *parent)
    : QObject(parent)
    , m_socket(new QUdpSocket(this))
{
    m_timer.setInterval(AnnounceIntervalMs);
    connect(&m_timer, &QTimer::timeout, this, &DiscoveryAnnouncer::announce);
}

void DiscoveryAnnouncer::start(const QString &name, quint16 port, const QString &fingerprint)
{
    QJsonObject o;
    o[QStringLiteral("app")] = AppTag;
    o[QStringLiteral("v")] = int(proto::Version);
    o[QStringLiteral("name")] = name;
    o[QStringLiteral("port")] = int(port);
    o[QStringLiteral("fp")] = fingerprint;
    m_datagram = QJsonDocument(o).toJson(QJsonDocument::Compact);
    announce();
    m_timer.start();
}

void DiscoveryAnnouncer::stop()
{
    m_timer.stop();
}

void DiscoveryAnnouncer::announce()
{
    QList<QHostAddress> targets{QHostAddress(QHostAddress::Broadcast)};
    const auto ifaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface &iface : ifaces) {
        const auto f = iface.flags();
        if (!(f & QNetworkInterface::IsUp) || !(f & QNetworkInterface::IsRunning) || (f & QNetworkInterface::IsLoopBack)
            || !(f & QNetworkInterface::CanBroadcast))
            continue;
        for (const QNetworkAddressEntry &e : iface.addressEntries()) {
            if (e.ip().protocol() == QAbstractSocket::IPv4Protocol && !e.broadcast().isNull()
                && !targets.contains(e.broadcast()))
                targets << e.broadcast();
        }
    }
    for (const QHostAddress &t : std::as_const(targets))
        m_socket->writeDatagram(m_datagram, t, proto::DiscoveryPort);
}

DiscoveryBrowser::DiscoveryBrowser(QObject *parent)
    : QObject(parent)
    , m_socket(new QUdpSocket(this))
{
    m_listening = m_socket->bind(QHostAddress::AnyIPv4, proto::DiscoveryPort,
                                 QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint);
    connect(m_socket, &QUdpSocket::readyRead, this, &DiscoveryBrowser::onReadyRead);
    m_pruneTimer.setInterval(1000);
    connect(&m_pruneTimer, &QTimer::timeout, this, &DiscoveryBrowser::prune);
    m_pruneTimer.start();
}

QVariantList DiscoveryBrowser::hosts() const
{
    QVariantList list;
    for (const Entry &e : m_entries) {
        list << QVariantMap{{QStringLiteral("name"), e.name},
                            {QStringLiteral("address"), e.address},
                            {QStringLiteral("port"), e.port},
                            {QStringLiteral("fingerprint"), e.fingerprint}};
    }
    return list;
}

void DiscoveryBrowser::onReadyRead()
{
    bool changed = false;
    while (m_socket->hasPendingDatagrams()) {
        const QNetworkDatagram dg = m_socket->receiveDatagram(4096);
        const QJsonObject o = QJsonDocument::fromJson(dg.data()).object();
        if (o.value(QStringLiteral("app")).toString() != AppTag)
            continue;
        const int port = o.value(QStringLiteral("port")).toInt();
        if (port <= 0 || port > 65535)
            continue;
        bool ok = false;
        const QHostAddress v4(dg.senderAddress().toIPv4Address(&ok));
        if (!ok)
            continue;

        Entry e;
        e.name = o.value(QStringLiteral("name")).toString().left(64);
        e.address = v4.toString();
        e.port = quint16(port);
        e.fingerprint = o.value(QStringLiteral("fp")).toString().left(32);
        e.lastSeen = QDateTime::currentMSecsSinceEpoch();

        auto it = std::find_if(m_entries.begin(), m_entries.end(), [&](const Entry &x) {
            return x.address == e.address && x.port == e.port;
        });
        if (it == m_entries.end()) {
            m_entries << e;
            changed = true;
        } else {
            changed |= it->name != e.name || it->fingerprint != e.fingerprint;
            *it = e;
        }
    }
    if (changed)
        emit hostsChanged();
}

void DiscoveryBrowser::prune()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const auto removed = m_entries.removeIf([now](const Entry &e) { return now - e.lastSeen > ExpireMs; });
    if (removed)
        emit hostsChanged();
}
