#pragma once

namespace H
{
    void InstallInventoryHooks();
}
#include "includeHooks.h"
#include <atomic>
#include <cstdint>

enum EClientFrameStage : int
{
    FRAME_NET_UPDATE_POSTDATAUPDATE_START = 2,
    FRAME_NET_UPDATE_POSTDATAUPDATE_END,
    FRAME_NET_FULL_FRAME_UPDATE_ON_REMOVE,
    FRAME_RENDER_START,
    FRAME_RENDER_END,
    FRAME_NET_UPDATE_END,
    FRAME_NET_CREATION,
    FRAME_RESTORE_SERVER_STATE,
    FRAME_SIMULATE_END
};

class C_CSWeaponBase;
class WeaponGraphController;
class IGameEvent;
struct CLegacyGameUI;
struct RadioTextMessage;

// Track in flight callbacks so the DLL is not unloaded while one is still executing.
struct CallbackGuard
{
    std::atomic_uint32_t& counter;

    CallbackGuard(std::atomic_uint32_t& c) : counter(c)
    {
        counter.fetch_add(1, std::memory_order_acq_rel);
    }

    ~CallbackGuard()
    {
        counter.fetch_sub(1, std::memory_order_acq_rel);
    }
};

namespace H
{
    void __fastcall hkFrameStageNotify(void* instance, int stage);
    bool __fastcall hkMouseInputEnabled(void* instance);
    void* hkIsRelativeMouseMode(void* instance, bool active);

    inline CInlineHookObj<decltype(&hkFrameStageNotify)> FrameStageNotify{};
    inline CInlineHookObj<decltype(&hkMouseInputEnabled)> MouseInputEnabled{};
    inline CInlineHookObj<decltype(&hkIsRelativeMouseMode)> IsRelativeMouseMode{};

    inline std::atomic_uint32_t ActiveCallbacks{0};

    void* __fastcall hkAgentVoiceStart(void* system, void* out, std::uint32_t opaque, std::uint32_t guid, std::uint32_t eventHash, int source, std::uint16_t seed, const void* packedParams, std::uint32_t packedSize, const void* timing);
    void __fastcall hkAgentRadioText(void* hud, const RadioTextMessage* message);
    std::uintptr_t __fastcall hkAgentLevelInit(void* manager);
    std::uintptr_t __fastcall hkAgentLevelShutdown(void* manager);
    std::int64_t __fastcall hkMusicBackground(CLegacyGameUI* ui);
    void __fastcall hkMusicEvent(void* instance, IGameEvent* event);
    void __fastcall hkMusicCue(void* context, int cue, std::uint16_t kit, float nativeValue);
    char __fastcall hkKnifeInspect(C_CSWeaponBase* weapon);
    std::int64_t __fastcall hkKnifeReflect(WeaponGraphController* controller, C_CSWeaponBase* weapon);

    inline CInlineHookObj<decltype(&hkAgentVoiceStart)> AgentVoiceStart{};
    inline CInlineHookObj<decltype(&hkAgentRadioText)> AgentRadioText{};
    inline CInlineHookObj<decltype(&hkAgentLevelInit)> AgentLevelInit{};
    inline CInlineHookObj<decltype(&hkAgentLevelShutdown)> AgentLevelShutdown{};
    inline CInlineHookObj<decltype(&hkMusicBackground)> MusicBackground{};
    inline CInlineHookObj<decltype(&hkMusicEvent)> MusicEvent{};
    inline CInlineHookObj<decltype(&hkMusicCue)> MusicCue{};
    inline CInlineHookObj<decltype(&hkKnifeInspect)> KnifeInspect{};
    inline CInlineHookObj<decltype(&hkKnifeReflect)> KnifeReflect{};

    class Hooks
    {
    public:
        void init();
        void shutdown();
    };
}
