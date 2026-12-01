#pragma once

#include "FileTransfer.h"
#include "Protocol.h"

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QSettings>
#include <QTimer>
#include <QVariantMap>

class HostCore;
class LocalMedia;
class MessageChannel;

// QML facade for "share this computer".
//
// Service mode: the background service is running; this object is a
// client of its control pipe and mirrors its state.
// Local mode: no service; sharing runs inside this process (portable use,
// no UAC / lock screen / Ctrl+Alt+Del support).
class HostService : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Host)
    QML_SINGLETON
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY changed)
    Q_PROPERTY(Status status READ status NOTIFY changed)
    Q_PROPERTY(QString pin READ pin NOTIFY changed)
    Q_PROPERTY(int port READ port NOTIFY changed)
    Q_PROPERTY(QString hostName READ hostName NOTIFY changed)
    Q_PROPERTY(QStringList addresses READ addresses NOTIFY changed)
    Q_PROPERTY(QString fingerprint READ fingerprint NOTIFY changed)
    Q_PROPERTY(QString viewerName READ viewerName NOTIFY changed)
    Q_PROPERTY(QString viewerAddress READ viewerAddress NOTIFY changed)
    Q_PROPERTY(bool allowControl READ allowControl WRITE setAllowControl NOTIFY changed)
    Q_PROPERTY(bool lanOnly READ lanOnly WRITE setLanOnly NOTIFY changed)
    Q_PROPERTY(bool hasPassword READ hasPassword NOTIFY changed)
    Q_PROPERTY(QString encoderName READ encoderName NOTIFY changed)
    Q_PROPERTY(QString errorString READ errorString NOTIFY changed)
    Q_PROPERTY(FileTransfer *transfers READ transfers CONSTANT)
    Q_PROPERTY(bool serviceMode READ serviceMode NOTIFY serviceChanged)
    // True while neither the service connection nor in-process sharing is up.
    Q_PROPERTY(bool starting READ starting NOTIFY serviceChanged)
    Q_PROPERTY(bool serviceInstalled READ serviceInstalled NOTIFY serviceChanged)
    Q_PROPERTY(bool serviceBusy READ serviceBusy NOTIFY serviceChanged)
    Q_PROPERTY(QString serviceMessage READ serviceMessage NOTIFY serviceChanged)
public:
    enum Status { Off, Waiting, Authenticating, Connected };
    Q_ENUM(Status)

    explicit HostService(QObject *parent = nullptr);
    ~HostService() override;

    bool enabled() const;
    void setEnabled(bool on);
    Status status() const;
    QString pin() const;
    int port() const;
    QString hostName() const;
    QStringList addresses() const;
    QString fingerprint() const;
    QString viewerName() const;
    QString viewerAddress() const;
    bool allowControl() const;
    void setAllowControl(bool allow);
    bool lanOnly() const;
    void setLanOnly(bool lanOnly);
    bool hasPassword() const;
    QString encoderName() const;
    QString errorString() const;
    FileTransfer *transfers() const { return m_transfers; }

    bool serviceMode() const { return !m_control.isNull(); }
    bool starting() const;
    bool serviceInstalled() const { return m_serviceInstalled; }
    bool serviceBusy() const { return m_serviceProcess != nullptr; }
    QString serviceMessage() const { return m_serviceMessage; }

    Q_INVOKABLE void regeneratePin();
    Q_INVOKABLE void disconnectViewer();
    Q_INVOKABLE void setPassword(const QString &password);
    Q_INVOKABLE void clearPassword() { setPassword({}); }
    Q_INVOKABLE void installService();
    Q_INVOKABLE void uninstallService();

    // The service runs only while the app is open; call on quit.
    void stopServiceOnExit();

signals:
    void changed();
    void serviceChanged();

private:
    QVariant value(const char *key) const { return m_state.value(QLatin1String(key)); }
    void refreshMode();
    void enterLocalMode();
    void leaveLocalMode();
    bool connectToService();
    void onControlMessage(proto::Msg type, const QByteArray &payload);
    void applyState(const QVariantMap &state);
    void runElevated(const QString &argument, const QString &busyText);
    void pollElevated();
    void sendControl(proto::Msg type, const QByteArray &payload = {});
    void applyPendingCommands();

    QSettings m_settings;
    QVariantMap m_state;
    int m_pendingEnabled = -1; // -1 none, 0 off, 1 on (requested before a backend was up)
    FileTransfer *m_transfers;

    // Local mode
    LocalMedia *m_localMedia = nullptr;
    HostCore *m_core = nullptr;

    // Service mode
    QPointer<MessageChannel> m_control;
    bool m_serviceInstalled = false;
    QTimer m_modeTimer;
    QElapsedTimer m_startClock; // since we asked the SCM to start the service

    // Elevated --install-service / --uninstall-service in progress
    void *m_serviceProcess = nullptr;
    QTimer m_serviceTimer;
    QString m_serviceMessage;
    QString m_pendingAction;
};
