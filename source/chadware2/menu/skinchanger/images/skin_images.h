#pragma once

#include <D3D11.h>
#include <vector>

#include "../../../features/skinchanger/item_schema.h"

struct IWICImagingFactory;

namespace SkinImages
{
    struct Image
    {
        ID3D11ShaderResourceView* texture = nullptr;
        unsigned int width = 0;
        unsigned int height = 0;

        [[nodiscard]] explicit operator bool() const
        {
            return texture != nullptr;
        }
    };

    bool Initialize(ID3D11Device* device);
    void Shutdown();

    void PrecacheAll();

    const Image* GetItemIcon(const ItemDefinitionInfo& item);
    const Image* GetPaintKitImage(const ItemDefinitionInfo& item, const PaintKitInfo& paintKit);
    const Image* GetModelPreview(const ItemDefinitionInfo& item);

    void UpdateStickerCache(const std::vector<const StickerKitInfo*>& stickers);
    void ClearStickerCache();
    const Image* GetStickerImage(const StickerKitInfo& sticker);

    void StartMusicKitCache();

    // Owned and destroyed by the preparation worker, independent of render COM state.
    class MusicImagePreparation
    {
        IWICImagingFactory* factory = nullptr;
        bool attempted = false;
        bool comInitialized = false;

    public:
        MusicImagePreparation() = default;
        ~MusicImagePreparation();
        MusicImagePreparation(const MusicImagePreparation&) = delete;
        MusicImagePreparation& operator=(const MusicImagePreparation&) = delete;
        IWICImagingFactory* Factory();
    };

    void PrepareMusicKitImages(MusicImagePreparation& preparation);
    void UploadMusicKitImages();
    void StopMusicKitPreparation();
    const Image* GetMusicKitImage(int id);
}
