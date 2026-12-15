#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "../../interfaces/CEconItemSystem/CEconItemSystem.h"

struct ItemDefinitionInfo
{
    std::uint16_t definitionIndex = 0;

    std::string baseName;
    std::string typeName;

    std::string modelName;
    std::string schemaModelName;
    std::string simpleWeaponName;
    std::string weaponName;
    std::string itemName;
    std::string displayName;
    std::string agentVoicePrefix;
    std::string agentVoiceKey;
    bool hasAgentVoiceMetadata = false;

    bool isWeapon = false;
    bool isKnife = false;
    bool isGlove = false;
    bool isAgent = false;
    bool hasUsableAgentModel = false;
    bool isTerroristAgent = false;
    bool isCounterTerroristAgent = false;
};

struct PaintKitInfo
{
    int id = 0;
    int rarity = 0;

    std::string name;
    std::string descriptionTag;
    std::string displayName;

    bool usesOldModel = false;
};

struct StickerKitInfo
{
    int id = 0;

    std::string name;
    std::string itemName;
    std::string displayName;
    std::string material;
    std::string sortName;
    std::string searchText;
};

struct MusicKitInfo
{
    int id = 0;
    std::string name;
    std::string displayName;
    std::string inventoryImage;
    std::string searchText;

    // LegacyGameUI retains this pointer beyond reset. Never substitute c_str()
    // from a DLL owned string for the engine owned definition name.
    const char* nativeName = nullptr;
};

class ItemSchema
{
public:
    bool Initialize();
    void Reset();

    [[nodiscard]] bool IsInitialized() const
    {
        return m_initialized;
    }

    [[nodiscard]] const std::vector<ItemDefinitionInfo>& GetItems() const
    {
        return m_items;
    }

    [[nodiscard]] const std::vector<PaintKitInfo>& GetPaintKits() const
    {
        return m_paintKits;
    }

    [[nodiscard]] const std::vector<StickerKitInfo>& GetStickerKits() const
    {
        return m_stickerKits;
    }

    [[nodiscard]] const ItemDefinitionInfo* GetItem(std::uint16_t definitionIndex) const;
    [[nodiscard]] const PaintKitInfo* GetPaintKit(int paintKitId) const;
    [[nodiscard]] const StickerKitInfo* GetStickerKit(int stickerKitId) const;
    [[nodiscard]] const MusicKitInfo* GetMusicKit(int musicKitId) const;

    [[nodiscard]] const std::vector<MusicKitInfo>& GetMusicKits() const
    {
        return m_musicKits;
    }

    [[nodiscard]] const std::vector<PaintKitInfo>* GetPaintKitsForItem(std::uint16_t definitionIndex);

private:
    bool BuildItemList();
    bool BuildPaintKitList();
    void BuildStickerKitList(std::string_view itemsGame);
    void BuildMusicKitList(std::string_view itemsGame);
    bool BuildCompatiblePaintKitList(std::uint16_t definitionIndex);

    [[nodiscard]] bool IsPaintKitForItem(const char* itemName, const char* paintKitName) const;

private:
    bool m_initialized = false;

    CSource2Client* m_source2Client = nullptr;
    CEconItemSystem* m_itemSystem = nullptr;
    CEconItemSchema* m_schema = nullptr;

    std::vector<ItemDefinitionInfo> m_items;
    std::vector<PaintKitInfo> m_paintKits;
    std::vector<StickerKitInfo> m_stickerKits;
    std::vector<MusicKitInfo> m_musicKits;

    std::unordered_map<std::uint16_t, std::vector<PaintKitInfo>> m_itemPaintKits;
};

namespace Skins
{
    inline ItemSchema g_ItemSchema;
}
