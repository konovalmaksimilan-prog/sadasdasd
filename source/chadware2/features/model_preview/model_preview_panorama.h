#pragma once

#include "model_preview.h"

namespace ModelPreviewPanorama
{
    bool Initialize(ID3D11Device* device, ID3D11DeviceContext* context);
    void Shutdown();

    void ProcessMainThread();
    void TickRenderThread();

    void Request(const ModelPreview::Request& request);
    void SetRotation(float rotationX, float rotationY);
    void KeepAlive();
    void Close();

    [[nodiscard]] ModelPreview::Frame GetFrame();
    [[nodiscard]] ModelPreview::Status GetStatus();
    [[nodiscard]] const char* GetStatusText();
}
