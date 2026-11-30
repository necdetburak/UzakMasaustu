#pragma once

#include "FileTransfer.h"
#include "InputInjector.h"
#include "Protocol.h"

#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QSslCertificate>
#include <QSslKey>
#include <QTimer>

class DiscoveryAnnouncer;
class MessageChannel;
class QSslServer;
class StreamWorker;

// "Share this computer": TLS server, PIN authentication, screen streaming
// and input injection for one viewer at a time.
class HostService : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Host)
    QML_SINGLETON
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(Status status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString pin READ pin NOTIFY pinChanged)
    Q_PROPERTY(int port READ port NOTIFY enabledChanged)
    Q_PROPERTY(QString hostName READ hostName CONSTANT)
    Q_PROPERTY(QStringList addresses READ addresses NOTIFY enabledChanged)
    Q_PROPERTY(QString fingerprint READ fingerprint NOTIFY enabledChanged)
    Q_PROPERTY(QString viewerName READ viewerName NOTIFY statusChanged)
    Q_PROPERTY(QString viewerAddress READ viewerAddress NOTIFY statusChanged)
    Q_PROPERTY(bool allowControl READ allowControl WRITE setAllowControl NOTIFY allowControlChanged)
    Q_PROPERTY(QString encoderName READ encoderName NOTIFY encoderNameChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorStringChanged)
    Q_PROPERTY(FileTransfer *transfers READ transfers CONSTANT)
public:
    enum Status { Off, Waiting, Authenticating, Connected };
    Q_ENUM(Status)

    explicit HostService(QObject *parent = nullptr);
    ~HostService() override;

    bool enabled() const { return m_status != Off; }
    void setEnabled(bool on);
    Status status() const { return m_status; }
    QString pin() const;
    int port() const;
    QString hostName() const;
    QStringList addresses() const;
    QString fingerprint() const { return m_fingerprint; }
    QString viewerName() const { return m_viewerName; }
    QString viewerAddress() const;
    bool allowControl() const { return m_allowControl; }
    void setAllowControl(bool allow);
    QString encoderName() const { return m_encoderName; }
    QString errorString() const { return m_error; }
    FileTransfer *transfers() const { return m_transfers; }

    Q_INVOKABLE void regeneratePin();
    Q_INVOKABLE void disconnectViewer();

signals:
    void enabledChanged();
    void statusChanged();
    void pinChanged();
    void allowControlChanged();
    void encoderNameChanged();
    void errorStringChanged();

private:
    void setStatus(Status s);
    void setError(const QString &e);
    void onPendingConnection();
    void onMessage(proto::Msg type, const QByteArray &payload);
    void onChannelClosed();
    void sendChallenge();
    void startStreaming();
    void stopStreaming();
    void updateBacklog();

    QSslServer *m_server = nullptr;
    DiscoveryAnnouncer *m_announcer = nullptr;
    QPointer<MessageChannel> m_channel;
    StreamWorker *m_worker = nullptr;
    FileTransfer *m_transfers = nullptr;
    InputInjector m_input;
    QTimer m_authTimer;

    QSslCertificate m_cert;
    QSslKey m_key;
    QString m_fingerprint;
    QString m_pin;
    QByteArray m_nonce;
    int m_attemptsOnConnection = 0;
    int m_failedTotal = 0;

    Status m_status = Off;
    QString m_viewerName;
    bool m_allowControl = true;
    QString m_encoderName;
    QString m_error;
};
