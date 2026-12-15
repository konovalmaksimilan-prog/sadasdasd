#pragma once

#include <cstdint>

namespace MusicKitRuntime
{
    constexpr std::uint16_t NormalizeId(int id)
    {
        return id > 0 && id < 0xFFFF ? static_cast<std::uint16_t>(id) : 0;
    }

    // The caller reacquires native objects before each observation. This state
    // stores identity values only and never dereferences a retired object.
    struct InventoryOverride
    {
        std::uint32_t identity = 0xFFFFFFFFu;
        std::uintptr_t services = 0;
        std::uint16_t baseline = 0;
        std::uint16_t applied = 0;
        bool active = false;

        void Forget()
        {
            *this = {};
        }

        std::uint16_t Update(std::uint32_t currentIdentity, std::uintptr_t currentServices, std::uint16_t observed, std::uint16_t desired)
        {
            if (!currentServices || currentIdentity == 0xFFFFFFFFu)
            {
                Forget();
                return observed;
            }

            if (active && (identity != currentIdentity || services != currentServices))
                Forget();

            if (!desired)
            {
                const auto restored = active && observed == applied ? baseline : observed;
                Forget();
                return restored;
            }

            if (!active || observed != applied)
                baseline = observed;

            identity = currentIdentity;
            services = currentServices;
            applied = desired;
            active = true;
            return desired;
        }
    };
}
