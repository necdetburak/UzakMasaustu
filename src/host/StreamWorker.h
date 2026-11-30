#pragma once

#include <QRect>
#include <QThread>
#include <QVariantList>
#include <atomic>

// Capture -> NV12 -> H.264 loop running on its own thread.
class StreamWorker : public QThread
{
    Q_OBJECT
public:
    explicit StreamWorker(QObject *parent = nullptr);
    ~StreamWorker() override;

    void stop();
    void requestKeyFrame() { m_forceKey = true; }
    // Switches capture to another monitor (index from monitorsChanged()).
    void selectMonitor(int index) { m_monitor = index; }
    // While congested (network backlog too high) encoding pauses.
    void setCongested(bool congested) { m_congested = congested; }

signals:
    // Each entry: {x, y, width, height, primary}.
    void monitorsChanged(const QVariantList &monitors, int current);
    void formatChanged(int width, int height, const QString &encoderName, const QRect &desktopRect);
    void packetReady(const QByteArray &data, bool keyFrame, qint64 timestamp);
    void errorOccurred(const QString &message);

protected:
    void run() override;

private:
    std::atomic_bool m_stop{false};
    std::atomic_bool m_forceKey{false};
    std::atomic_int m_monitor{0};
    std::atomic_bool m_congested{false};
};
