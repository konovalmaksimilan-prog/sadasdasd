#pragma once

#include <cstddef>
#include <cstdint>
#include "../handle.h"

// Partial layouts for private HUD data not exposed by the entity schema.
struct HudAddonEntry
{
    uint8_t pad_00[0xC];
    CBaseHandle entityHandle;
};

struct HudAddonDictionary
{
    std::uint32_t count;
    std::uint32_t allocationFlags;
    HudAddonEntry* entries;

    [[nodiscard]] std::uint32_t Capacity() const
    {
        return allocationFlags & 0x7FFFFFFFu;
    }
};

struct HudWeaponAddonLayout
{
    uint8_t pad_00[0x1328];
    HudAddonDictionary addons;
    uint8_t pad_1338[0x20];
    std::uint8_t keychainState;
};
