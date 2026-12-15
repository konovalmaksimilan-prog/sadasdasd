#include "chadware2.h"

#include "features/model_preview/model_preview.h"
#include "features/skinchanger/item_schema.h"
#include "features/skinchanger/music_kit_changer.h"
#include "menu/skinchanger/images/skin_images.h"

bool ChadWare2::init(HWND& window, ID3D11Device* pDevice, ID3D11DeviceContext* pContext, ID3D11RenderTargetView* mainRenderTargetView)
{
    schema.init("client.dll", 0);
    if (!interfaces.init())
        return false;

    renderer.menu.init(window, pDevice, pContext, mainRenderTargetView);
    ModelPreview::Initialize(pDevice, pContext);
    hooks.init();
    Skins::g_ItemSchema.Initialize();
    SkinImages::Initialize(pDevice);
    MusicKitChanger::Initialize();
    SkinImages::StartMusicKitCache();
    return true;
}
