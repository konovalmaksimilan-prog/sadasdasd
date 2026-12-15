#pragma once

#include <cstddef>
#include <cstdint>

struct CLegacyGameUI
{
    static constexpr int MainMenuState = 3;

    uint8_t pad_00[0x188];
    const char* RequestedMusic; // 0x188
    const char* RequestedCategory; // 0x190
    // -1.0f means the native preview setter holds no saved audio state.
    float SavedPreviewMenuVolume; // 0x198
    uint8_t pad_19C[0x24];
    std::int32_t State; // 0x1C0

    bool IsMainMenu() const
    {
        return State == MainMenuState;
    }
};
