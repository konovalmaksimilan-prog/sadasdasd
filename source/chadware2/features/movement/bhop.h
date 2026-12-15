#pragma once
#include <atomic>

namespace Bhop {
    inline std::atomic<bool> bhopEnabled{ false };
    inline std::atomic<bool> autoStrafeEnabled{ false };

    // Опционально: если захочешь, чтобы Ctrl тоже триггерил бхоп —
    // включи тумблер. По умолчанию ВЫКЛ, чтобы Ctrl работал как crouch.
    inline std::atomic<bool> ctrlJumpEnabled{ false };

    void Initialize();
    void Shutdown();
}