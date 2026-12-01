#pragma once

#include "Protocol.h"

#include <QHostAddress>
#include <QObject>
#include <QPointer>
#include <QSslCertificate>
#include <QSslKey>
#include <QTimer>
#include <QVariantMap>

class DiscoveryAnnouncer;
class MediaEndpoint;
class MessageChannel;
class QSettings;
class QSslServer;

// The sharing side of a connection, independent of UI and process model:
// TLS server, LAN discovery announcements, PIN/password authentication,
// relaying video/input between the viewer and a MediaEndpoint.
// File-transfer messages are passed out via fileMessage() / sendToViewer().
class HostCore : public QObject
{
    Q_OBJECT
public:
    enum Status { Off, Waiting, Authenticating, Connected };
    Q_ENUM(Status)

    // `settings` must outlive the core. Persisted keys: enabled,
    // allowControl, lanOnly, authSalt, passwordKey.
    HostCore(MediaEndpoint *media, QSettings *settings, QObject *parent = nullptr);
    ~HostCore() override;

    bool enabled() const { return m_status != Off; }
    Status status() const { return m_status; }
    bool wantEnabled() const; // persisted preference

    void setEnabled(bool on);
    void setAllowControl(bool allow);
    void setLanOnly(bool lanOnly);
    // Empty password removes it.
    void setPassword(const QString &password);
    void regeneratePin();
    void disconnectViewer();

    // File-transfer relay.
    void sendToViewer(proto::Msg type, const QByteArray &payload);
    qint64 viewerPendingBytes() const;
    bool viewerConnected() const { return m_status == Connected; }

    // Everything a UI needs, as one map (sent over the control pipe in
    // service mode). Keys: enabled, status, pin, port, hostName,
    // fingerprint, viewerName, viewerAddress, allowControl, lanOnly,
    // hasPassword, encoderName, error.
    QVariantMap snapshot() const;

    static bool isLanAddress(const QHostAddress &address);

signals:
    void changed();
    void fileMessage(proto::Msg type, const QByteArray &payload);
    void viewerFlushed();
    void viewerConnectedChanged(bool connected);

private:
    void setStatus(Status s);
    void setError(const QString &e);
    void onPendingConnection();
    void onMessage(proto::Msg type, const QByteArray &payload);
    void onChannelClosed();
    void sendChallenge();
    void onAuthResponse(const QByteArray &proof);
    void forwardToViewer(proto::Msg type, const QByteArray &payload);
    void updateCongestion();
    bool lockedOut();

    QPointer<MediaEndpoint> m_media; // owned elsewhere; may die first
    QSettings *m_settings;
    QSslServer *m_server = nullptr;
    DiscoveryAnnouncer *m_announcer;
    QPointer<MessageChannel> m_channel;
    QTimer m_authTimer;

    QSslCertificate m_cert;
    QSslKey m_key;
    QByteArray m_fingerprintRaw;
    QString m_fingerprint;
    QString m_pin;
    QByteArray m_pinKey;
    QByteArray m_salt;
    QByteArray m_passwordKey;
    QByteArray m_nonce;
    int m_attemptsOnConnection = 0;
    int m_failuresSincePin = 0;
    QList<qint64> m_recentFailures; // ms since epoch

    Status m_status = Off;
    QString m_viewerName;
    QString m_viewerAddress;
    bool m_allowControl = true;
    bool m_lanOnly = true;
    bool m_congested = false;
    QString m_encoderName;
    QString m_error;
};
