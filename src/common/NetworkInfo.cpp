#include "NetworkInfo.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QNetworkAccessManager>
#include <QNetworkDatagram>
#include <QNetworkInterface>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUdpSocket>
#include <QXmlStreamReader>

namespace {

constexpr int SsdpTimeoutMs = 3000;
constexpr int HttpTimeoutMs = 4000;
constexpr int LocalRefreshMs = 10'000;

const QHostAddress SsdpGroup(QStringLiteral("239.255.255.250"));
constexpr quint16 SsdpPort = 1900;

bool isPrivateOrCgnat(const QHostAddress &a)
{
    bool v4 = false;
    const quint32 ip = a.toIPv4Address(&v4);
    if (!v4)
        return a.isPrivateUse() || a.isLinkLocal() || a.isLoopback();
    return a.isPrivateUse() || a.isLinkLocal() || a.isLoopback() || (ip & 0xFFC00000u) == 0x64400000u; // 100.64/10
}

// Finds the WAN connection service in a UPnP device description.
// Returns {controlURL, serviceType}.
QPair<QString, QString> findWanService(const QByteArray &xml, QString *urlBase)
{
    QXmlStreamReader r(xml);
    QString serviceType, controlUrl;
    QPair<QString, QString> best;
    while (!r.atEnd()) {
        r.readNext();
        if (!r.isStartElement())
            continue;
        const auto name = r.name();
        if (name == QLatin1String("URLBase")) {
            *urlBase = r.readElementText().trimmed();
        } else if (name == QLatin1String("service")) {
            serviceType.clear();
            controlUrl.clear();
        } else if (name == QLatin1String("serviceType")) {
            serviceType = r.readElementText().trimmed();
        } else if (name == QLatin1String("controlURL")) {
            controlUrl = r.readElementText().trimmed();
            if (best.first.isEmpty()
                && (serviceType.startsWith(QLatin1String("urn:schemas-upnp-org:service:WANIPConnection:"))
                    || serviceType.startsWith(QLatin1String("urn:schemas-upnp-org:service:WANPPPConnection:"))))
                best = {controlUrl, serviceType};
        }
    }
    return best;
}

} // namespace

NetworkInfo::NetworkInfo(QObject *parent)
    : QObject(parent)
    , m_net(new QNetworkAccessManager(this))
{
    m_ssdpTimeout.setSingleShot(true);
    m_ssdpTimeout.setInterval(SsdpTimeoutMs);
    connect(&m_ssdpTimeout, &QTimer::timeout, this, [this] {
        if (m_ssdp) {
            m_ssdp->deleteLater();
            m_ssdp = nullptr;
        }
        if (m_state == Checking && m_pendingRequests == 0)
            finishExternal(Unavailable, {}, None);
    });

    // Adapters come and go (Wi-Fi, VPN); keep the list fresh.
    m_localTimer.setInterval(LocalRefreshMs);
    connect(&m_localTimer, &QTimer::timeout, this, &NetworkInfo::updateLocal);
    m_localTimer.start();

    updateLocal();
    startUpnp();
}

void NetworkInfo::refresh()
{
    updateLocal();
    startUpnp();
}

void NetworkInfo::copyToClipboard(const QString &text) const
{
    if (QClipboard *cb = QGuiApplication::clipboard())
        cb->setText(text);
}

void NetworkInfo::updateLocal()
{
    QVariantList list;
    const auto ifaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface &iface : ifaces) {
        const auto f = iface.flags();
        if (!(f & QNetworkInterface::IsUp) || !(f & QNetworkInterface::IsRunning) || (f & QNetworkInterface::IsLoopBack))
            continue;
        for (const QNetworkAddressEntry &e : iface.addressEntries()) {
            const QHostAddress ip = e.ip();
            if (ip.protocol() != QAbstractSocket::IPv4Protocol || ip.isLinkLocal())
                continue;
            list << QVariantMap{{QStringLiteral("address"), ip.toString()},
                                {QStringLiteral("interfaceName"), iface.humanReadableName()}};
        }
    }
    if (list != m_local) {
        m_local = list;
        emit localAddressesChanged();
    }
}

void NetworkInfo::finishExternal(ExternalState state, const QString &address, ExternalSource source)
{
    m_state = state;
    m_external = address;
    m_source = source;
    m_cgnat = state == Known && isPrivateOrCgnat(QHostAddress(address));
    emit externalChanged();
}

// --- UPnP IGD: SSDP discovery -> device description -> GetExternalIPAddress

void NetworkInfo::startUpnp()
{
    if (m_ssdp)
        return;
    m_triedLocations.clear();
    m_pendingRequests = 0;
    m_state = Checking;
    emit externalChanged();

    m_ssdp = new QUdpSocket(this);
    if (!m_ssdp->bind(QHostAddress::AnyIPv4, 0)) {
        m_ssdp->deleteLater();
        m_ssdp = nullptr;
        finishExternal(Unavailable, {}, None);
        return;
    }
    connect(m_ssdp, &QUdpSocket::readyRead, this, &NetworkInfo::onSsdpReadyRead);
    const char *targets[] = {"urn:schemas-upnp-org:device:InternetGatewayDevice:1",
                             "urn:schemas-upnp-org:device:InternetGatewayDevice:2",
                             "urn:schemas-upnp-org:service:WANIPConnection:1"};
    for (const char *st : targets) {
        const QByteArray msg = QByteArray("M-SEARCH * HTTP/1.1\r\n"
                                          "HOST: 239.255.255.250:1900\r\n"
                                          "MAN: \"ssdp:discover\"\r\n"
                                          "MX: 2\r\n"
                                          "ST: ")
            + st + "\r\n\r\n";
        m_ssdp->writeDatagram(msg, SsdpGroup, SsdpPort);
    }
    m_ssdpTimeout.start();
}

void NetworkInfo::onSsdpReadyRead()
{
    while (m_ssdp && m_ssdp->hasPendingDatagrams()) {
        const QNetworkDatagram dg = m_ssdp->receiveDatagram(8192);
        const QList<QByteArray> lines = dg.data().split('\n');
        for (const QByteArray &raw : lines) {
            const QByteArray line = raw.trimmed();
            if (!line.toLower().startsWith("location:"))
                continue;
            const QUrl location(QString::fromLatin1(line.mid(9).trimmed()));
            // Only follow descriptions served by the device that answered,
            // and only on the local network.
            bool ok = false;
            const QHostAddress sender(dg.senderAddress().toIPv4Address(&ok));
            if (!location.isValid() || location.scheme() != QLatin1String("http")
                || QHostAddress(location.host()) != sender || !isPrivateOrCgnat(sender)
                || m_triedLocations.contains(location))
                continue;
            m_triedLocations << location;
            fetchDescription(location);
        }
    }
}

void NetworkInfo::fetchDescription(const QUrl &location)
{
    QNetworkRequest req(location);
    req.setTransferTimeout(HttpTimeoutMs);
    ++m_pendingRequests;
    QNetworkReply *reply = m_net->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, location] {
        reply->deleteLater();
        --m_pendingRequests;
        if (m_state != Checking)
            return;
        QString urlBase;
        const auto [control, serviceType] = findWanService(reply->readAll(), &urlBase);
        if (!control.isEmpty()) {
            const QUrl base = urlBase.isEmpty() ? location : QUrl(urlBase);
            const QUrl controlUrl = base.resolved(QUrl(control));
            if (controlUrl.host() == location.host()) {
                requestExternalIp(controlUrl, serviceType);
                return;
            }
        }
        if (m_pendingRequests == 0 && !m_ssdpTimeout.isActive())
            finishExternal(Unavailable, {}, None);
    });
}

void NetworkInfo::requestExternalIp(const QUrl &controlUrl, const QString &serviceType)
{
    const QByteArray body = QByteArray("<?xml version=\"1.0\"?>"
                                       "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
                                       "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\">"
                                       "<s:Body><u:GetExternalIPAddress xmlns:u=\"")
        + serviceType.toLatin1() + "\"/></s:Body></s:Envelope>";
    QNetworkRequest req(controlUrl);
    req.setTransferTimeout(HttpTimeoutMs);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QByteArray("text/xml; charset=\"utf-8\""));
    req.setRawHeader("SOAPAction", "\"" + serviceType.toLatin1() + "#GetExternalIPAddress\"");
    ++m_pendingRequests;
    QNetworkReply *reply = m_net->post(req, body);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        --m_pendingRequests;
        if (m_state != Checking)
            return;
        QXmlStreamReader r(reply->readAll());
        QString ip;
        while (!r.atEnd()) {
            r.readNext();
            if (r.isStartElement() && r.name() == QLatin1String("NewExternalIPAddress"))
                ip = r.readElementText().trimmed();
        }
        const QHostAddress addr(ip);
        if (!addr.isNull() && addr.protocol() == QAbstractSocket::IPv4Protocol && ip != QLatin1String("0.0.0.0")) {
            finishExternal(Known, addr.toString(), Router);
            return;
        }
        if (m_pendingRequests == 0 && !m_ssdpTimeout.isActive())
            finishExternal(Unavailable, {}, None);
    });
}

// --- Explicit fallback: public web service --------------------------------

void NetworkInfo::lookupViaInternet()
{
    m_state = Checking;
    emit externalChanged();
    QNetworkRequest req(QUrl(QStringLiteral("https://api.ipify.org")));
    req.setTransferTimeout(HttpTimeoutMs * 2);
    req.setHeader(QNetworkRequest::UserAgentHeader, QByteArray("Mozilla/5.0"));
    QNetworkReply *reply = m_net->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        const QHostAddress addr(QString::fromLatin1(reply->readAll().trimmed()));
        if (reply->error() == QNetworkReply::NoError && !addr.isNull())
            finishExternal(Known, addr.toString(), Internet);
        else
            finishExternal(Unavailable, {}, None);
    });
}
