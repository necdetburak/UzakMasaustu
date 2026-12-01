#pragma once

#include "FileTransfer.h"
#include "Protocol.h"

#include <QElapsedTimer>
#include <QImage>
#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QSize>
#include <QThread>
#include <QTimer>

class DecodeWorker;
class MessageChannel;
#include <QSslSocket>

// "Connect to another computer": TLS client, PIN entry, video and input.
class ViewerSession : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Viewer)
    QML_SINGLETON
    Q_PROPERTY(State state READ state NOTIFY stateChanged)
    Q_PROPERTY(QString hostName READ hostName NOTIFY hostChanged)
    Q_PROPERTY(QString hostAddress READ hostAddress NOTIFY hostChanged)
    Q_PROPERTY(QString fingerprint READ fingerprint NOTIFY hostChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorStringChanged)
    Q_PROPERTY(QSize frameSize READ frameSize NOTIFY frameSizeChanged)
    Q_PROPERTY(QString encoderName READ encoderName NOTIFY frameSizeChanged)
    Q_PROPERTY(double fps READ fps NOTIFY statsChanged)
    Q_PROPERTY(double bitrateKbps READ bitrateKbps NOTIFY statsChanged)
    Q_PROPERTY(QVariantList monitors READ monitors NOTIFY monitorsChanged)
    Q_PROPERTY(int currentMonitor READ currentMonitor NOTIFY monitorsChanged)
    Q_PROPERTY(FileTransfer *transfers READ transfers CONSTANT)
public:
    enum State { Idle, Connecting, AwaitingPin, Authenticating, Connected };
    Q_ENUM(State)

    explicit ViewerSession(QObject *parent = nullptr);
    ~ViewerSession() override;

    State state() const { return m_state; }
    QString hostName() const { return m_hostName; }
    QString hostAddress() const { return m_hostAddress; }
    QString fingerprint() const { return m_fingerprint; }
    QString errorString() const { return m_error; }
    QSize frameSize() const { return m_frameSize; }
    QString encoderName() const { return m_encoderName; }
    double fps() const { return m_fps; }
    double bitrateKbps() const { return m_kbps; }
    FileTransfer *transfers() const { return m_transfers; }
    QVariantList monitors() const { return m_monitors; }
    int currentMonitor() const { return m_currentMonitor; }

    // address: "host", "host:port" or "[ipv6]:port"
    Q_INVOKABLE void connectTo(const QString &address);
    Q_INVOKABLE void submitPin(const QString &pin);
    Q_INVOKABLE void disconnectFromHost();
    Q_INVOKABLE void clearError();
    Q_INVOKABLE void selectMonitor(int index);
    Q_INVOKABLE void sendCtrlAltDel();

    // Input (called by RemoteView)
    void sendMouseMove(quint16 nx, quint16 ny);
    void sendMouseButton(quint8 button, bool down);
    void sendWheel(qint16 dx, qint16 dy);
    void sendKey(quint32 virtualKey, quint32 scanCode, bool down);

signals:
    void stateChanged();
    void hostChanged();
    void errorStringChanged();
    void frameSizeChanged();
    void statsChanged();
    void monitorsChanged();
    void frameReady(const QImage &image);
    // Internal: to decode thread
    void decodeRequested(const QByteArray &data, bool keyFrame, qint64 timestamp);
    void resetRequested(int width, int height);

private:
    void setState(State s);
    void setError(const QString &e);
    void onEncrypted();
    void onMessage(proto::Msg type, const QByteArray &payload);
    void onClosed(const QString &reason);
    void teardown();
    void requestKeyFrame();
    QString reasonText(const QString &code) const;
    QString unreachableHint() const;

    QPointer<QSslSocket> m_socket; // before the channel exists
    QPointer<MessageChannel> m_channel;
    FileTransfer *m_transfers;
    QThread m_decodeThread;
    DecodeWorker *m_decoder = nullptr;
    QTimer m_connectTimer;
    QTimer m_statsTimer;
    QElapsedTimer m_keyRequestClock;

    State m_state = Idle;
    QString m_hostName;
    QString m_hostAddress;
    QString m_fingerprint;
    QByteArray m_fingerprintRaw;
    QByteArray m_nonce;
    QByteArray m_salt;
    QString m_error;
    QSize m_frameSize;
    QString m_encoderName;
    double m_fps = 0;
    double m_kbps = 0;
    int m_frameCount = 0;
    qint64 m_byteCount = 0;
    bool m_userClosed = false;
    QVariantList m_monitors;
    int m_currentMonitor = 0;
};
