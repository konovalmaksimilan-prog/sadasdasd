#pragma once

class C_BaseEntity;
class C_CSWeaponBase;
class C_CSPlayerPawn;
class C_EconItemView;

namespace Config
{
    struct item_skin_t;
}

namespace SkinApplication
{
    enum class ItemKind
    {
        Weapon,
        Knife
    };

    bool NeedsUpdate(C_CSWeaponBase* weapon, C_EconItemView* item, const Config::item_skin_t& config, bool forceUpdate, ItemKind kind);
    bool IsDefaultState(C_CSWeaponBase* weapon, C_EconItemView* item, ItemKind kind);

    void Apply(C_CSWeaponBase* weapon, C_EconItemView* item, const Config::item_skin_t& config, C_CSPlayerPawn* localPawn, ItemKind kind);
    void ApplyDefault(C_CSWeaponBase* weapon, C_EconItemView* item, C_CSPlayerPawn* localPawn, ItemKind kind);

    bool RebuildHudKeychainAddon(C_BaseEntity* weapon, C_CSPlayerPawn* localPawn);

    void ClearHudWeaponIconFor(C_BaseEntity* weapon);
    void RegenerateSkins();
}
