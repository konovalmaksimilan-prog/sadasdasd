#include "skin_application.h"
#include "../../../patterns.h"
#include "econ_item_attribute_manager.h"
#include "item_schema.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <cstddef>
#include <string>
#include <unordered_map>
#include <excpt.h>

#include "../../config/config.h"
#include "../../interfaces/interfaces.h"
#include "../../utils/memory/patternscan/patternscan.h"

#include <cs2/entity/C_BaseEntity/C_BaseEntity.h>
#include <cs2/entity/CCompositeMaterialOwner/CCompositeMaterialOwner.h>
#include <cs2/entity/C_CS2HudModelWeapon/C_CS2HudModelWeapon.h>
#include <cs2/hud/HudWeaponSelection.h>
#include <cs2/entity/C_EntityInstance/C_EntityInstance.h>
#include <cs2/entity/C_EconEntity/C_EconEntity.h>
#include <cs2/entity/C_CSWeaponBase/C_CSWeaponBase.h>
#include <cs2/entity/C_CSPlayerPawn/C_CSPlayerPawn.h>

namespace
{
    constexpr int ITEM_QUALITY_NORMAL = 0;
    constexpr int ITEM_QUALITY_UNUSUAL = 3;
    constexpr int ITEM_QUALITY_STRANGE = 9;

    using BuildModernWeaponSkinMaterialFn = void(__fastcall*)(C_EconItemView*, void*, std::int64_t, int, char, char, void*);
    using ReleaseCompositeMaterialsFn = void(__fastcall*)(CCompositeMaterialOwner*, bool);

    struct WeaponStickerState
    {
        std::uint16_t definitionIndex = 0;
        int effectiveCount = 0;
    };

    // CS2 does not clear the old sticker composite when the sticker list becomes
    // empty. Track the previous count so the native release is only used for N -> 0.
    std::unordered_map<std::uintptr_t, WeaponStickerState> g_WeaponStickerStates;

    int GetEffectiveStickerCount(const Config::item_skin_t& config)
    {
        int count = 0;

        for (const auto& sticker : config.stickers)
        {
            if (sticker.enabled && sticker.kit > 0)
                ++count;
        }

        return count;
    }

    bool UpdateStickerState(C_CSWeaponBase* weapon, C_EconItemView* item, int effectiveCount)
    {
        if (!weapon || !item)
            return false;

        const std::uintptr_t key = reinterpret_cast<std::uintptr_t>(weapon);
        const std::uint16_t definitionIndex = item->m_iItemDefinitionIndex();
        const auto it = g_WeaponStickerStates.find(key);

        bool finalStickerRemoved = false;

        if (it != g_WeaponStickerStates.end() && it->second.definitionIndex == definitionIndex)
            finalStickerRemoved = it->second.effectiveCount > 0 && effectiveCount == 0;

        g_WeaponStickerStates[key] = {definitionIndex, effectiveCount};
        return finalStickerRemoved;
    }

    ReleaseCompositeMaterialsFn GetReleaseCompositeMaterials()
    {
        const auto fn = M::ResolveCached([]
        {
            return reinterpret_cast<ReleaseCompositeMaterialsFn>(M::scan("client.dll", Patterns::ReleaseCompositeMaterials));
        });
        return fn;
    }

    void ReleaseEntityCompositeMaterials(C_BaseEntity* entity, bool stampGeneration)
    {
        CCompositeMaterialOwner* owner = GetCompositeMaterialOwner(entity);
        if (!owner)
            return;

        const auto release = GetReleaseCompositeMaterials();

        if (!release)
            return;

        __try
        {
            release(owner, stampGeneration);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
    }

    int GetBaseQuality(SkinApplication::ItemKind kind)
    {
        return kind == SkinApplication::ItemKind::Knife ? ITEM_QUALITY_UNUSUAL : ITEM_QUALITY_NORMAL;
    }

    int GetDesiredQuality(const Config::item_skin_t& config, SkinApplication::ItemKind kind)
    {
        return config.statTrakEnabled ? ITEM_QUALITY_STRANGE : GetBaseQuality(kind);
    }

    int GetDesiredStatTrak(const Config::item_skin_t& config)
    {
        return config.statTrakEnabled ? (std::max)(0, config.statTrakKills) : -1;
    }

    float GetDesiredWear(const Config::item_skin_t& config)
    {
        return std::clamp(config.wear, 0.0001f, 1.0f);
    }

    int GetDesiredSeed(const Config::item_skin_t& config)
    {
        return std::clamp(config.seed, 0, 1000);
    }

    C_BaseEntity* FindHudWeapon(C_BaseEntity* weapon, C_CSPlayerPawn* localPawn)
    {
        if (!weapon || !localPawn || !I::GameEntity || !I::GameEntity->Instance)
            return nullptr;

        const CBaseHandle armsHandle = localPawn->m_hHudModelArms();

        if (!armsHandle.valid())
            return nullptr;

        C_BaseEntity* hudArms = I::GameEntity->Instance->Get<C_BaseEntity>(armsHandle.index());

        if (!hudArms)
            return nullptr;

        CGameSceneNode* armsNode = hudArms->m_pGameSceneNode();

        if (!armsNode)
            return nullptr;

        for (CGameSceneNode* node = armsNode->GetChild(); node; node = node->GetNextSibling())
        {
            CEntityInstance* nodeOwner = node->GetOwner();

            if (!nodeOwner)
                continue;

            C_BaseEntity* hudEntity = reinterpret_cast<C_BaseEntity*>(nodeOwner);
            const CBaseHandle ownerHandle = hudEntity->m_hOwnerEntity();

            if (!ownerHandle.valid())
                continue;

            C_BaseEntity* ownerEntity = I::GameEntity->Instance->Get<C_BaseEntity>(ownerHandle.index());

            if (ownerEntity == weapon)
                return hudEntity;
        }

        return nullptr;
    }

    std::uintptr_t FindHudElement(const char* name)
    {
        using Fn = std::uintptr_t(__fastcall*)(const char*);

        const auto fn = M::ResolveCached([]
        {
            return reinterpret_cast<Fn>(M::scan("client.dll", Patterns::FindHudElement));
        });
        return fn ? fn(name) : 0;
    }

    void ClearHudWeaponIconAtIndex(std::uintptr_t hudWeapons, std::int32_t index, std::int64_t unknown)
    {
        const auto callAddress = M::ResolveCached([]
        {
            return M::scan("client.dll", Patterns::ClearHudWeapon);
        });

        if (!callAddress)
            return;

        using Fn = std::int64_t(__fastcall*)(std::uintptr_t, std::int32_t, std::int64_t);

        const auto fn = reinterpret_cast<Fn>(reinterpret_cast<std::uintptr_t>(callAddress) + 5 + *reinterpret_cast<std::int32_t*>(callAddress + 1));

        fn(hudWeapons, index, unknown);
    }

    BuildModernWeaponSkinMaterialFn GetBuildModernWeaponSkinMaterial()
    {
        const auto fn = M::ResolveCached([]
        {
            return reinterpret_cast<BuildModernWeaponSkinMaterialFn>(M::scan("client.dll", Patterns::BuildModernSkin));
        });
        return fn;
    }

    void BuildModernWeaponSkinMaterial(C_EconItemView* item, void* model)
    {
        if (!item || !model)
            return;

        const auto fn = GetBuildModernWeaponSkinMaterial();

        if (fn)
            fn(item, model, 0, 2048, 0, 0, nullptr);
    }

    void SetCustomName(C_EconItemView* item, const std::string& name)
    {
        if (!item)
            return;

        char* customName = item->m_szCustomName();

        if (!customName)
            return;

        if (name.empty())
        {
            customName[0] = '\0';
            return;
        }

        strncpy_s(customName, 161, name.c_str(), _TRUNCATE);
    }

    std::uint64_t GetMeshMask(int paintKit)
    {
        const PaintKitInfo* paintKitInfo = Skins::g_ItemSchema.GetPaintKit(paintKit);
        return paintKitInfo && paintKitInfo->usesOldModel ? 2ULL : 1ULL;
    }

    void SetMeshGroup(C_BaseEntity* entity, std::uint64_t meshMask)
    {
        if (!entity)
            return;

        if (CGameSceneNode* sceneNode = entity->m_pGameSceneNode())
            sceneNode->SetMeshGroupMask(meshMask);
    }

    void ApplyWeaponMaterial(C_CSWeaponBase* weapon, C_EconItemView* item, C_CSPlayerPawn* localPawn, std::uint64_t meshMask, bool finalStickerRemoved, bool replacementCompositeExpected)
    {
        C_BaseEntity* hudWeapon = FindHudWeapon(weapon, localPawn);

        if (finalStickerRemoved)
        {
            // If a paint kit remains, clear the old composite ownership without running
            // the derived empty-material callback. The replacement paint only composite
            // is built immediately below, avoiding a transient stock material reapply.
            // The HUD model has its own owner and must be cleared separately on N -> 0.
            const bool stampGeneration = !replacementCompositeExpected;
            ReleaseEntityCompositeMaterials(weapon, stampGeneration);
            ReleaseEntityCompositeMaterials(hudWeapon, stampGeneration);
        }

        SetMeshGroup(weapon, meshMask);
        SetMeshGroup(hudWeapon, meshMask);

        BuildModernWeaponSkinMaterial(item, weapon);

        if (hudWeapon)
            BuildModernWeaponSkinMaterial(item, hudWeapon);
    }

    void ApplyKnifeMaterial(C_CSWeaponBase* weapon, C_EconItemView* item, C_CSPlayerPawn* localPawn, std::uint64_t meshMask)
    {
        SetMeshGroup(weapon, meshMask);
        BuildModernWeaponSkinMaterial(item, weapon);

        C_BaseEntity* hudWeapon = FindHudWeapon(weapon, localPawn);

        SetMeshGroup(hudWeapon, meshMask);

        if (hudWeapon)
            BuildModernWeaponSkinMaterial(item, hudWeapon);
    }
}

bool SkinApplication::RebuildHudKeychainAddon(C_BaseEntity* weapon, C_CSPlayerPawn* localPawn)
{
    C_BaseEntity* hudWeapon = FindHudWeapon(weapon, localPawn);

    if (!hudWeapon || !weapon || !I::GameEntity || !I::GameEntity->Instance)
        return false;

    constexpr std::uint32_t KEYCHAIN_HASH = 0x0AA5272A; // Native dictionary hash of "keychain".
    using AddonDictFindFn = std::uint32_t(__fastcall*)(HudAddonDictionary*, const char*, std::uint32_t, bool*);
    using UtilRemoveFn = void(__fastcall*)(C_BaseEntity*);

    const auto findAddon = M::ResolveCached([]
    {
        return reinterpret_cast<AddonDictFindFn>(M::scan("client.dll", Patterns::FindHudKeychainAddon));
    });

    const auto utilRemove = M::ResolveCached([]
    {
        return reinterpret_cast<UtilRemoveFn>(M::scan("client.dll", Patterns::RemoveHudKeychainAddon));
    });

    if (!findAddon || !utilRemove)
        return false;

    const CBaseHandle worldWeaponHandle = hudWeapon->m_hOwnerEntity();
    if (!worldWeaponHandle.valid())
        return false;

    C_BaseEntity* resolvedWorldWeapon = I::GameEntity->Instance->Get<C_BaseEntity>(worldWeaponHandle.index());
    if (resolvedWorldWeapon != weapon)
        return false;

    auto* hud = reinterpret_cast<HudWeaponAddonLayout*>(hudWeapon);
    HudAddonDictionary& dictionary = hud->addons;
    const std::uint32_t addonIndex = findAddon(&dictionary, "keychain", KEYCHAIN_HASH, nullptr);

    if (addonIndex != INVALID_EHANDLE_INDEX)
    {
        if (addonIndex >= dictionary.Capacity() || !dictionary.entries)
            return false;

        CBaseHandle& addonHandle = dictionary.entries[addonIndex].entityHandle;
        if (addonHandle.valid())
        {
            if (C_BaseEntity* addon = I::GameEntity->Instance->Get<C_BaseEntity>(addonHandle.index()))
                utilRemove(addon);

            addonHandle = CBaseHandle{};
        }
    }

    hud->keychainState = 0xFFu;
    return true;
}

bool SkinApplication::NeedsUpdate(C_CSWeaponBase* weapon, C_EconItemView* item, const Config::item_skin_t& config, bool forceUpdate, ItemKind kind)
{
    if (!weapon || !item)
        return false;

    if (forceUpdate)
        return true;

    if (weapon->m_nFallbackPaintKit() != config.paintKit)
        return true;

    if (weapon->m_nFallbackSeed() != GetDesiredSeed(config))
        return true;

    if (weapon->m_flFallbackWear() != GetDesiredWear(config))
        return true;

    if (weapon->m_nFallbackStatTrak() != GetDesiredStatTrak(config))
        return true;

    if (item->m_iEntityQuality() != GetDesiredQuality(config, kind))
        return true;

    char* customName = item->m_szCustomName();

    if (!customName)
        return !config.customName.empty();

    return std::strncmp(customName, config.customName.c_str(), 160) != 0;
}

bool SkinApplication::IsDefaultState(C_CSWeaponBase* weapon, C_EconItemView* item, ItemKind kind)
{
    if (!weapon || !item)
        return true;

    if (weapon->m_nFallbackPaintKit() != 0)
        return false;

    if (weapon->m_nFallbackStatTrak() != -1)
        return false;

    if (item->m_iEntityQuality() != GetBaseQuality(kind))
        return false;

    char* customName = item->m_szCustomName();

    return !customName || customName[0] == '\0';
}

void SkinApplication::Apply(C_CSWeaponBase* weapon, C_EconItemView* item, const Config::item_skin_t& config, C_CSPlayerPawn* localPawn, ItemKind kind)
{
    if (!weapon || !item || !localPawn)
        return;

    const bool finalStickerRemoved =
        kind == ItemKind::Weapon && UpdateStickerState(weapon, item, GetEffectiveStickerCount(config));

    const float wear = GetDesiredWear(config);
    const int seed = GetDesiredSeed(config);
    const int statTrak = GetDesiredStatTrak(config);

    if (!EconItemAttributeManager::Remove(item))
        return;

    item->m_iItemIDHigh() = 0xFFFFFFFFu;
    item->m_bInitialized() = true;
    item->m_bDisallowSOC() = false;
    item->m_bRestoreCustomMaterialAfterPrecache() = true;
    item->m_iEntityQuality() = GetDesiredQuality(config, kind);

    weapon->m_nFallbackPaintKit() = config.paintKit;
    weapon->m_nFallbackSeed() = seed;
    weapon->m_flFallbackWear() = wear;
    weapon->m_nFallbackStatTrak() = statTrak;

    EconItemAttributeManager::StickerArray stickers{};
    EconItemAttributeManager::KeychainData keychain{};

    if (kind == ItemKind::Weapon)
    {
        for (std::size_t i = 0; i < stickers.size() && i < config.stickers.size(); ++i)
        {
            stickers[i].enabled = config.stickers[i].enabled;
            stickers[i].kit = config.stickers[i].kit;
            stickers[i].wear = config.stickers[i].wear;
            stickers[i].scale = config.stickers[i].scale;
            stickers[i].rotation = config.stickers[i].rotation;
            stickers[i].offsetX = config.stickers[i].offsetX;
            stickers[i].offsetY = config.stickers[i].offsetY;
        }

        keychain.enabled = config.keychain.enabled && config.keychain.id > 0;
        keychain.id = config.keychain.id;
        keychain.seed = config.keychain.seed;
        keychain.offsetX = config.keychain.offsetX;
        keychain.offsetY = config.keychain.offsetY;
        keychain.offsetZ = config.keychain.offsetZ;
    }

    EconItemAttributeManager::Create(
        item,
        config.paintKit,
        wear,
        seed,
        statTrak,
        0,
        kind == ItemKind::Weapon ? &stickers : nullptr,
        kind == ItemKind::Weapon ? &keychain : nullptr);

    // Keep the live keychain hidden from the normal HUD/material refresh; the
    // deferred keychain pass restores the ID and rebuilds the native world/HUD charm.
    if (kind == ItemKind::Weapon && keychain.enabled)
        EconItemAttributeManager::SetKeychainId(item, 0);

    SetCustomName(item, config.customName);
    item->m_name_description_ptr() = 0;

    const std::uint64_t meshMask = GetMeshMask(config.paintKit);

    if (kind == ItemKind::Knife)
    {
        ApplyKnifeMaterial(weapon, item, localPawn, meshMask);
        return;
    }

    ApplyWeaponMaterial(weapon, item, localPawn, meshMask, finalStickerRemoved, config.paintKit > 0);
}

void SkinApplication::ApplyDefault(C_CSWeaponBase* weapon, C_EconItemView* item, C_CSPlayerPawn* localPawn, ItemKind kind)
{
    if (!weapon || !item || !localPawn)
        return;

    const bool finalStickerRemoved =
        kind == ItemKind::Weapon && UpdateStickerState(weapon, item, 0);

    if (!EconItemAttributeManager::Remove(item))
        return;

    item->m_iEntityQuality() = GetBaseQuality(kind);
    item->m_bInitialized() = true;
    item->m_bDisallowSOC() = false;
    item->m_bRestoreCustomMaterialAfterPrecache() = true;

    weapon->m_nFallbackPaintKit() = 0;
    weapon->m_nFallbackSeed() = 0;
    weapon->m_flFallbackWear() = 0.0f;
    weapon->m_nFallbackStatTrak() = -1;

    SetCustomName(item, {});
    item->m_name_description_ptr() = 0;

    if (kind == ItemKind::Knife)
    {
        SetMeshGroup(weapon, 1ULL);

        C_BaseEntity* hudWeapon = FindHudWeapon(weapon, localPawn);

        SetMeshGroup(hudWeapon, 1ULL);
        return;
    }

    C_BaseEntity* hudWeapon = FindHudWeapon(weapon, localPawn);

    if (finalStickerRemoved)
    {
        // No custom paint composite will replace the sticker material in the default
        // state, so use the native stamped release to reapply the base material now.
        ReleaseEntityCompositeMaterials(weapon, true);
        ReleaseEntityCompositeMaterials(hudWeapon, true);
    }

    weapon->PostDataUpdate(1);

    SetMeshGroup(weapon, 1ULL);
    SetMeshGroup(hudWeapon, 1ULL);
}

void SkinApplication::ClearHudWeaponIconFor(C_BaseEntity* weapon)
{
    if (!weapon || !I::GameEntity || !I::GameEntity->Instance)
        return;

    __try
    {
        const std::uintptr_t hud = FindHudElement("HudWeaponSelection");

        if (!hud)
            return;

        auto* selection = HudWeaponSelectionLayout::FromHudElement(hud);
        const HudWeaponSelectionEntry* data = selection->entries;
        const std::int32_t count = selection->count;

        if (!data || count <= 0 || count > 64)
            return;

        for (std::int32_t i = count - 1; i >= 0; --i)
        {
            const std::int32_t handle = data[i].weaponHandle;

            if (handle < 0)
                continue;

            C_BaseEntity* hudWeapon = I::GameEntity->Instance->Get<C_BaseEntity>(handle & ENT_ENTRY_MASK);

            if (hudWeapon == weapon)
            {
                ClearHudWeaponIconAtIndex(reinterpret_cast<std::uintptr_t>(selection), i, 0);
                return;
            }
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

void SkinApplication::RegenerateSkins()
{
    using Fn = void(__fastcall*)();

    const Fn fn = M::ResolveCached([]
    {
        return reinterpret_cast<Fn>(M::scan("client.dll", Patterns::RegenerateSkins));
    });

    if (fn)
        fn();
}
