#pragma once

#include <cstddef>
#include <cstdint>

struct HudWeaponSelectionEntry
{
    uint8_t pad_00[0x38];
    std::int32_t weaponHandle;
    uint8_t pad_3C[0xC];
};

struct HudWeaponSelectionLayout
{
    uint8_t pad_00[0x50];
    std::int32_t count;
    uint8_t pad_54[0x4];
    HudWeaponSelectionEntry* entries;
    uint8_t pad_60[0x38];
    void* hudElementVtable;

    [[nodiscard]] static HudWeaponSelectionLayout* FromHudElement(std::uintptr_t element)
    {
        return reinterpret_cast<HudWeaponSelectionLayout*>(element - offsetof(HudWeaponSelectionLayout, hudElementVtable));
    }
};
