#pragma once

#include <QByteArray>
#include <QDataStream>
#include <QIODevice>
#include <QtGlobal>

// Wire protocol shared by host and viewer.
//
// Every message on the TLS stream is framed as:
//   [quint32 big-endian length N][quint8 type][N-1 bytes payload]
// Payloads are QDataStream-encoded (version Qt_6_0) unless noted.
namespace proto {

constexpr quint32 Version = 1;
constexpr quint16 DefaultTcpPort = 45455;
constexpr quint16 DiscoveryPort = 45456;
constexpr quint32 MaxMessageSize = 32 * 1024 * 1024;
constexpr int MaxPinAttemptsPerConnection = 3;

enum class Msg : quint8 {
    // Handshake
    Hello = 1,        // viewer->host: quint32 version, QString viewerName
    Challenge = 2,    // host->viewer: QByteArray nonce, QString hostName
    AuthResponse = 3, // viewer->host: QByteArray hmac
    AuthResult = 4,   // host->viewer: bool ok, QString reasonCode

    // Video (host->viewer unless noted)
    VideoFormat = 10,     // qint32 width, qint32 height, QString encoderName
    VideoFrame = 11,      // quint8 flags (bit0 = keyframe), qint64 timestamp(100ns), QByteArray annexB
    RequestKeyFrame = 12, // viewer->host: (empty)
    MonitorList = 13,     // host->viewer: QVariantList monitors ({x,y,width,height,primary}), qint32 current
    SelectMonitor = 14,   // viewer->host: qint32 index

    // Input (viewer->host)
    MouseMove = 20,   // quint16 nx, quint16 ny (0..65535 over the shared screen)
    MouseButton = 21, // quint8 button, bool down
    MouseWheel = 22,  // qint16 dx, qint16 dy (in 1/8 degree, like QWheelEvent::angleDelta)
    Key = 23,         // quint32 virtualKey, quint32 scanCode (bit 8 = extended), bool down

    // File transfer (both directions)
    FileBegin = 30, // quint32 id, QString name, qint64 size
    FileChunk = 31, // quint32 id, QByteArray data
    FileEnd = 32,   // quint32 id
    FileAbort = 33, // quint32 id
};

enum MouseButtonId : quint8 { Left = 1, Right = 2, Middle = 3, X1 = 4, X2 = 5 };

// Reason codes carried in AuthResult / used for UI messages.
inline constexpr char ReasonWrongPin[] = "wrong_pin";
inline constexpr char ReasonBusy[] = "busy";
inline constexpr char ReasonTooManyAttempts[] = "too_many_attempts";
inline constexpr char ReasonVersion[] = "version";

inline void prepare(QDataStream &s) { s.setVersion(QDataStream::Qt_6_0); }

template<typename... Args>
QByteArray pack(const Args &...args)
{
    QByteArray b;
    QDataStream s(&b, QIODevice::WriteOnly);
    prepare(s);
    (s << ... << args);
    return b;
}

} // namespace proto
