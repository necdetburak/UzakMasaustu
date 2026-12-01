#pragma once

#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVariantList>

class QNetworkAccessManager;
class QNetworkReply;
class QUdpSocket;

// This computer's addresses for the home screen.
//
// Local (LAN) addresses come from the network adapters. The external
// (public) address is asked from the router via UPnP IGD, which stays on
// the local network; asking a public web service only happens when the
// user explicitly requests it (lookupViaInternet()).
class NetworkInfo : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Network)
    QML_SINGLETON
    // [{address, interfaceName}]
    Q_PROPERTY(QVariantList localAddresses READ localAddresses NOTIFY localAddressesChanged)
    Q_PROPERTY(QString externalAddress READ externalAddress NOTIFY externalChanged)
    Q_PROPERTY(ExternalState externalState READ externalState NOTIFY externalChanged)
    Q_PROPERTY(ExternalSource externalSource READ externalSource NOTIFY externalChanged)
    // True when the router's own WAN address is private/CGNAT, i.e. this
    // network sits behind another NAT and cannot be reached from outside.
    Q_PROPERTY(bool behindCgnat READ behindCgnat NOTIFY externalChanged)
public:
    enum ExternalState { Idle, Checking, Known, Unavailable };
    Q_ENUM(ExternalState)
    enum ExternalSource { None, Router, Internet };
    Q_ENUM(ExternalSource)

    explicit NetworkInfo(QObject *parent = nullptr);

    QVariantList localAddresses() const { return m_local; }
    QString externalAddress() const { return m_external; }
    ExternalState externalState() const { return m_state; }
    ExternalSource externalSource() const { return m_source; }
    bool behindCgnat() const { return m_cgnat; }

    // Re-reads adapters and asks the router again.
    Q_INVOKABLE void refresh();
    // Asks a public "what is my IP" service. Only on explicit user action.
    Q_INVOKABLE void lookupViaInternet();
    Q_INVOKABLE void copyToClipboard(const QString &text) const;

signals:
    void localAddressesChanged();
    void externalChanged();

private:
    void updateLocal();
    void startUpnp();
    void onSsdpReadyRead();
    void fetchDescription(const QUrl &location);
    void requestExternalIp(const QUrl &controlUrl, const QString &serviceType);
    void finishExternal(ExternalState state, const QString &address, ExternalSource source);

    QVariantList m_local;
    QString m_external;
    ExternalState m_state = Idle;
    ExternalSource m_source = None;
    bool m_cgnat = false;

    QNetworkAccessManager *m_net;
    QUdpSocket *m_ssdp = nullptr;
    QTimer m_ssdpTimeout;
    QTimer m_localTimer;
    QList<QUrl> m_triedLocations;
    int m_pendingRequests = 0;
};
