#pragma once

#include "config/config.h"
#include "hooks/hooks.h"
#include "interfaces/interfaces.h"
#include "renderer/renderer.h"
#include "utils/schema/schema.h"

class ChadWare2
{
public:
    bool init(HWND& window, ID3D11Device* pDevice, ID3D11DeviceContext* pContext, ID3D11RenderTargetView* mainRenderTargetView);

    Schema schema;
    Renderer renderer;
    H::Hooks hooks;
    I::Interfaces interfaces;
};

extern ChadWare2 chadware;
