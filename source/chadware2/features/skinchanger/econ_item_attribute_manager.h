#pragma once

#include <array>
#include <cstddef>

class C_EconItemView;

namespace EconItemAttributeManager
{
    constexpr std::size_t STICKER_SLOT_COUNT = 5;

    struct StickerData
    {
        bool enabled = false;
        int kit = 0;

        float wear = 0.0f;
        float scale = 1.0f;
        float rotation = 0.0f;

        float offsetX = 0.0f;
        float offsetY = 0.0f;
    };

    struct KeychainData
    {
        bool enabled = false;
        int id = 0;
        int seed = 0;

        float offsetX = 0.0f;
        float offsetY = 0.0f;
        float offsetZ = 0.0f;
    };

    using StickerArray = std::array<StickerData, STICKER_SLOT_COUNT>;

    void Create(C_EconItemView* item, int paintKit, float wear, int seed, int statTrak = -1, int statTrakScoreType = 0, const StickerArray* stickers = nullptr, const KeychainData* keychain = nullptr);
    // Removes the cosmetic attributes managed here and preserves unrelated attributes.
    bool Remove(C_EconItemView* item);

    // Replaces only sticker-related attributes on an existing item while preserving
    // paint, StatTrak, keychain and any other attributes already populated by the game.
    bool SyncStickers(C_EconItemView* item, const StickerArray& stickers);

    // Sets the raw keychain ID through the native attribute setter.
    bool SetKeychainId(C_EconItemView* item, int id);
}
