#include "econ_item_attribute_manager.h"
#include "sticker_placement.h"

#include <algorithm>
#include <bit>
#include <cstdint>

#include "../../interfaces/interfaces.h"
#include "../../../cs2/entity/C_EconEntity/C_EconEntity.h"

namespace
{
    struct AttributeDefinition
    {
        const char* name;
        std::uint16_t index;
    };

    constexpr AttributeDefinition Paint{"set item texture prefab", 6};
    constexpr AttributeDefinition Seed{"set item texture seed", 7};
    constexpr AttributeDefinition Wear{"set item texture wear", 8};
    constexpr AttributeDefinition StatTrak{"kill eater", 80};
    constexpr AttributeDefinition StatTrakScoreType{"kill eater score type", 81};
    constexpr AttributeDefinition KeychainId{"keychain slot 0 id", 299};
    constexpr AttributeDefinition KeychainOffsetX{"keychain slot 0 offset x", 300};
    constexpr AttributeDefinition KeychainOffsetY{"keychain slot 0 offset y", 301};
    constexpr AttributeDefinition KeychainOffsetZ{"keychain slot 0 offset z", 302};
    constexpr AttributeDefinition KeychainSeed{"keychain slot 0 seed", 306};

    enum StickerAttribute
    {
        StickerId,
        StickerWear,
        StickerScale,
        StickerRotation,
        StickerOffsetX,
        StickerOffsetY,
        StickerSchema,
        StickerAttributeCount
    };

    constexpr AttributeDefinition StickerDefinitions[EconItemAttributeManager::STICKER_SLOT_COUNT][StickerAttributeCount] =
    {
        {
            {"sticker slot 0 id", 113},
            {"sticker slot 0 wear", 114},
            {"sticker slot 0 scale", 115},
            {"sticker slot 0 rotation", 116},
            {"sticker slot 0 offset x", 278},
            {"sticker slot 0 offset y", 279},
            {"sticker slot 0 schema", 290}
        },
        {
            {"sticker slot 1 id", 117},
            {"sticker slot 1 wear", 118},
            {"sticker slot 1 scale", 119},
            {"sticker slot 1 rotation", 120},
            {"sticker slot 1 offset x", 280},
            {"sticker slot 1 offset y", 281},
            {"sticker slot 1 schema", 291}
        },
        {
            {"sticker slot 2 id", 121},
            {"sticker slot 2 wear", 122},
            {"sticker slot 2 scale", 123},
            {"sticker slot 2 rotation", 124},
            {"sticker slot 2 offset x", 282},
            {"sticker slot 2 offset y", 283},
            {"sticker slot 2 schema", 292}
        },
        {
            {"sticker slot 3 id", 125},
            {"sticker slot 3 wear", 126},
            {"sticker slot 3 scale", 127},
            {"sticker slot 3 rotation", 128},
            {"sticker slot 3 offset x", 284},
            {"sticker slot 3 offset y", 285},
            {"sticker slot 3 schema", 293}
        },
        {
            {"sticker slot 4 id", 129},
            {"sticker slot 4 wear", 130},
            {"sticker slot 4 scale", 131},
            {"sticker slot 4 rotation", 132},
            {"sticker slot 4 offset x", 286},
            {"sticker slot 4 offset y", 287},
            {"sticker slot 4 schema", 294}
        }
    };

    bool HasAttributeFunctions()
    {
        return I::EconItemViewSetOrAddAttributeValueByName && I::EconItemViewRemoveAttribute;
    }

    void SetFloatAttribute(C_EconItemView* item, const AttributeDefinition& attribute, float value)
    {
        item->SetOrAddAttributeValueByName(attribute.name, value);
    }

    void SetIntegerAttribute(C_EconItemView* item, const AttributeDefinition& attribute, std::int32_t value)
    {
        // Native callers pass stored_as_integer values as raw bits in the float argument.
        item->SetOrAddAttributeValueByName(attribute.name, std::bit_cast<float>(value));
    }
}

void EconItemAttributeManager::Create(C_EconItemView* item, int paintKit, float wear, int seed, int statTrak, int statTrakScoreType, const StickerArray* stickers, const KeychainData* keychain)
{
    if (!item || !HasAttributeFunctions())
        return;

    // Native setters own allocation, construction and item-description invalidation.
    // Apply attributes only on the existing game-thread item update paths.
    if (paintKit > 0)
    {
        SetFloatAttribute(item, Paint, static_cast<float>(paintKit));
        SetFloatAttribute(item, Seed, static_cast<float>(seed >= 0 ? seed : 0));
        SetFloatAttribute(item, Wear, wear >= 0.0f ? wear : 0.01f);
    }

    if (statTrak >= 0)
    {
        SetIntegerAttribute(item, StatTrak, statTrak);
        SetIntegerAttribute(item, StatTrakScoreType, statTrakScoreType);
    }

    if (stickers)
        SyncStickers(item, *stickers);

    if (keychain && keychain->enabled && keychain->id > 0)
    {
        SetIntegerAttribute(item, KeychainId, keychain->id);
        SetFloatAttribute(item, KeychainOffsetX, keychain->offsetX);
        SetFloatAttribute(item, KeychainOffsetY, keychain->offsetY);
        SetFloatAttribute(item, KeychainOffsetZ, keychain->offsetZ);
        SetIntegerAttribute(item, KeychainSeed, std::clamp(keychain->seed, 0, 100000));
    }
}

bool EconItemAttributeManager::SyncStickers(C_EconItemView* item, const StickerArray& stickers)
{
    if (!item || !HasAttributeFunctions())
        return false;

    for (std::size_t slot = 0; slot < stickers.size(); ++slot)
    {
        const auto& sticker = stickers[slot];
        const auto& definitions = StickerDefinitions[slot];

        if (!sticker.enabled || sticker.kit <= 0)
        {
            for (const auto& definition : definitions)
                item->RemoveAttribute(definition.index);

            continue;
        }

        SetIntegerAttribute(item, definitions[StickerId], sticker.kit);
        SetFloatAttribute(item, definitions[StickerWear], std::clamp(sticker.wear, 0.0f, 1.0f));
        SetFloatAttribute(item, definitions[StickerScale], std::clamp(sticker.scale, 0.1f, 5.0f));
        SetFloatAttribute(item, definitions[StickerRotation], std::clamp(sticker.rotation, -180.0f, 180.0f));

        if (sticker.offsetX != 0.0f || sticker.offsetY != 0.0f)
        {
            const StickerPlacement::Vec2 offset = StickerPlacement::ClampOffsets(sticker.offsetX, sticker.offsetY);
            SetFloatAttribute(item, definitions[StickerOffsetX], offset.x);
            SetFloatAttribute(item, definitions[StickerOffsetY], offset.y);
            SetIntegerAttribute(item, definitions[StickerSchema], 0);
        }
        else
        {
            item->RemoveAttribute(definitions[StickerOffsetX].index);
            item->RemoveAttribute(definitions[StickerOffsetY].index);
            item->RemoveAttribute(definitions[StickerSchema].index);
        }
    }

    return true;
}

bool EconItemAttributeManager::Remove(C_EconItemView* item)
{
    if (!item || !HasAttributeFunctions())
        return false;

    for (const auto& definition : {Paint, Seed, Wear, StatTrak, StatTrakScoreType, KeychainId, KeychainOffsetX, KeychainOffsetY, KeychainOffsetZ, KeychainSeed})
        item->RemoveAttribute(definition.index);

    for (const auto& slot : StickerDefinitions)
    {
        for (const auto& definition : slot)
            item->RemoveAttribute(definition.index);
    }

    return true;
}

bool EconItemAttributeManager::SetKeychainId(C_EconItemView* item, int id)
{
    if (!item || !HasAttributeFunctions())
        return false;

    SetIntegerAttribute(item, KeychainId, id);
    return true;
}
