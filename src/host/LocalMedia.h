#pragma once

#include "InputInjector.h"
#include "MediaEndpoint.h"

class StreamWorker;

// Capture/encode and input injection inside this process.
class LocalMedia : public MediaEndpoint
{
    Q_OBJECT
public:
    explicit LocalMedia(QObject *parent = nullptr);
    ~LocalMedia() override;

    void start() override;
    void stop() override;
    void handleViewerMessage(proto::Msg type, const QByteArray &payload) override;
    void setCongested(bool congested) override;

    // Applies an input message (MouseMove/MouseButton/MouseWheel/Key).
    // Shared with the agent, which owns its own injector.
    static void applyInput(InputInjector &injector, proto::Msg type, const QByteArray &payload);

private:
    StreamWorker *m_worker = nullptr;
    InputInjector m_input;
};
