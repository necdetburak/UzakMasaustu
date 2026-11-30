#pragma once

#include <QList>
#include <QRect>
#include <QString>
#include <cstdint>
#include <memory>
#include <vector>

// Captures one monitor with the DXGI Desktop Duplication API.
// Must be used from a single thread with COM initialized.
class ScreenCapturer
{
public:
    enum class Result { NewFrame, NoChange, Lost, Error };

    struct Monitor {
        QRect rect; // virtual-desktop (physical pixel) coordinates
        bool primary = false;
        QString deviceName; // e.g. \\.\DISPLAY2
    };

    // Monitors in index order: primary first, then left-to-right.
    static QList<Monitor> monitors();

    ScreenCapturer();
    ~ScreenCapturer();

    // Out-of-range indices fall back to the primary monitor.
    bool open(int monitorIndex, QString *error);
    void close();
    bool isOpen() const;
    int monitorIndex() const;

    // Waits up to timeoutMs for a desktop update. On NewFrame, `bgra` receives
    // a tightly packed (width*4 stride) copy of the screen.
    Result acquire(int timeoutMs, std::vector<uint8_t> &bgra, QString *error);

    int width() const;  // even-rounded capture width
    int height() const; // even-rounded capture height
    // Monitor rectangle in virtual-desktop (physical pixel) coordinates.
    QRect desktopRect() const;

private:
    struct Private;
    std::unique_ptr<Private> d;
};
