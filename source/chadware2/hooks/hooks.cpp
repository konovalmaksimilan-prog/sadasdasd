#include "hooks.h"

#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "../../patterns.h"
#include "../chadware2.h"
#include "../features/model_preview/model_preview.h"
#include "../features/skinchanger/skinchanger.h"
#include "../features/skinchanger/agent_voice_changer.h"
#include "../features/skinchanger/music_kit_changer.h"
#include "../features/skinchanger/knife_animation.h"
#include "../features/skinchanger/knife_model_changer.h"
#include "../features/unboxer/game_inventory.h"
#include "../features/unboxer/inventory_sync.h"
#include "../features/online/online.h"
#include "../globals/globals.h"
#include "../interfaces/interfaces.h"
#include "../utils/memory/patternscan/patternscan.h"
#include "../utils/memory/vfunc/vfunc.h"
#include "../../../external/kiero/minhook/include/MinHook.h"

namespace
{
    using LoadoutEquipFn = bool(__fastcall*)(void* api, const char* team, const char* itemId, const char* slot);
    using RunPanoramaScriptFn = std::int64_t(__fastcall*)(void*, void*, void*, void*);

    LoadoutEquipFn      oLoadoutEquip = nullptr;
    RunPanoramaScriptFn oRunPanoramaScript = nullptr;

    bool __fastcall hkLoadoutEquip(void* api, const char* team, const char* itemId, const char* slot)
    {
        const bool result = oLoadoutEquip ? oLoadoutEquip(api, team, itemId, slot) : false;

        if (!result || InventorySync::IsSyncing())
            return result;

        if (!team || !itemId || !slot)
            return result;

        const std::uint64_t id = _strtoui64(itemId, nullptr, 10);
        if (id == 0)
            return result;

        int teamIdx = -1;
        if (strcmp(team, "ct") == 0)
            teamIdx = Config::TEAM_CT;
        else if (strcmp(team, "t") == 0)
            teamIdx = Config::TEAM_T;
        else if (strcmp(team, "noteam") == 0)
            teamIdx = Config::liveTeam.load(std::memory_order_relaxed) & 1;

        if (teamIdx < 0)
            return result;

        GameInv::ItemSnapshot snap{};
        if (!GameInv::ReadItem(id, snap))
            return result;

        const std::uint16_t def = snap.definition;
        if (def == 0)
            return result;

        int kind = 0;
        if (strcmp(slot, "melee") == 0)
            kind = 1;
        else if (strcmp(slot, "clothing_hands") == 0)
            kind = 2;
        else if (strcmp(slot, "musickit") == 0)
            kind = 4;
        else if (strstr(slot, "agent") != nullptr)
            kind = 3;

        if (kind == 0 && KnifeModelChanger::IsKnifeDefinition(def))
            kind = 1;

        auto& lo = Config::GameLiveForTeam(teamIdx);

        // Стоковый/дефолтный предмет (quality == 0): отключаем кастомный скин
        if (snap.quality == 0)
        {
            if (kind == 1)
            {
                lo.knifeDefinition = 0;
            }
            else if (kind == 2)
            {
                lo.gloveDefinition = 0;
            }
            else if (kind == 3)
            {
                lo.agentDefinition = 0;
            }
            else if (kind == 4)
            {
                lo.musicKitId = 0;
            }
            else
            {
                auto it = lo.weapons.find(def);
                if (it != lo.weapons.end())
                {
                    it->second.enabled = false;
                    it->second.paintKit = 0;
                }
            }

            InventorySync::NotifyExternalEquip(teamIdx, kind, def, 0, slot);
            SkinChanger::ForceUpdate();
            return result;
        }

        // Собираем скин из реального предмета
        Config::item_skin_t skin{};
        skin.enabled = true;
        skin.paintKit = snap.paintKit;
        skin.seed = snap.seed;
        skin.wear = snap.wear;
        skin.statTrakEnabled = (snap.quality == 9);
        skin.customName = snap.customName;

        for (int i = 0; i < 5 && i < GameInv::STICKER_SLOTS; ++i)
        {
            const auto& st = snap.stickers[i];
            if (st.kit > 0)
            {
                skin.stickers[i].enabled = true;
                skin.stickers[i].kit = st.kit;
                skin.stickers[i].wear = st.wear;
                skin.stickers[i].rotation = st.rotation;
                skin.stickers[i].offsetX = st.offsetX;
                skin.stickers[i].offsetY = st.offsetY;
                skin.stickers[i].scale = 1.0f;
            }
        }

        if (kind == 1)
        {
            lo.knifeDefinition = def;
            lo.knives[def] = skin;
        }
        else if (kind == 2)
        {
            lo.gloveDefinition = def;
            lo.gloves[def] = skin;
        }
        else if (kind == 3)
        {
            lo.agentDefinition = def;
        }
        else if (kind == 4)
        {
            lo.musicKitId = def;
        }
        else
        {
            lo.weapons[def] = skin;
        }

        InventorySync::NotifyExternalEquip(teamIdx, kind, def, id, slot);
        SkinChanger::ForceUpdate();

        return result;
    }

    // Главный поток Panorama: безопасная точка для работы с SOCache/инвентарём
    std::int64_t __fastcall hkRunPanoramaScript(void* a1, void* a2, void* a3, void* a4)
    {
        InventorySync::Run();

        if (oRunPanoramaScript)
            return oRunPanoramaScript(a1, a2, a3, a4);

        return 0;
    }
}

void __fastcall H::hkFrameStageNotify(void* instance, int stage)
{
    CallbackGuard scope(ActiveCallbacks);
    const auto original = FrameStageNotify.GetOriginal();

    if (!original)
        return;

    KnifeAnimation::FrameStage(stage);

    if (stage == FRAME_NET_UPDATE_END)
    {
        const bool inGame = I::EngineClient && I::EngineClient->connected() && I::EngineClient->in_game();
        g_ctx->local_pawn = inGame ? I::GetLocalPawn() : nullptr;

        if (g_ctx->local_pawn)
        {
            SkinChanger::Run();
            Online::Tick(g_ctx->local_pawn, inGame);
        }
    }

    if (stage == FRAME_RENDER_END)
        AgentVoice::Update();

    if (stage == FRAME_RENDER_END)
        SkinChanger::RunAgentChanger();

    original(instance, stage);

    if (stage == FRAME_NET_UPDATE_END)
    {
        // Возвращаем синхронизацию инвентаря, но теперь она защищена проверками внутри Run()
        InventorySync::Run();

        SkinChanger::RunGloveChanger();
        SkinChanger::ProcessPendingKeychains();
        MusicKitChanger::UpdateInventory();

        const bool inGame = I::EngineClient && I::EngineClient->connected() && I::EngineClient->in_game();
        g_ctx->local_pawn = inGame ? I::GetLocalPawn() : nullptr;
    }

    if (stage == FRAME_RENDER_END)
        ModelPreview::ProcessMainThread();

    KnifeAnimation::FrameStage(stage);
}

bool __fastcall H::hkMouseInputEnabled(void* instance)
{
    CallbackGuard scope(ActiveCallbacks);
    const auto original = MouseInputEnabled.GetOriginal();
    return chadware.renderer.menu.showMenu ? false : original(instance);
}

void* H::hkIsRelativeMouseMode(void* instance, bool active)
{
    CallbackGuard scope(ActiveCallbacks);
    const auto original = IsRelativeMouseMode.GetOriginal();

    if (chadware.renderer.menu.showMenu)
        return original(instance, false);

    if (I::EngineClient && !I::EngineClient->in_game())
        return original(instance, false);

    return original(instance, active);
}

void* __fastcall H::hkAgentVoiceStart(void* system, void* out, std::uint32_t opaque, std::uint32_t guid,
    std::uint32_t eventHash, int source, std::uint16_t seed,
    const void* packedParams, std::uint32_t packedSize, const void* timing)
{
    CallbackGuard scope(ActiveCallbacks);
    const auto replacement = AgentVoice::SoundEvent(eventHash, source, seed);
    return AgentVoiceStart.GetOriginal()(system, out, opaque, guid, replacement, source, seed, packedParams, packedSize, timing);
}

void __fastcall H::hkAgentRadioText(void* hud, const RadioTextMessage* message)
{
    CallbackGuard scope(ActiveCallbacks);
    AgentVoice::ObserveRadio(message);
    AgentRadioText.GetOriginal()(hud, message);
}

std::uintptr_t __fastcall H::hkAgentLevelInit(void* manager)
{
    CallbackGuard scope(ActiveCallbacks);
    AgentVoice::LevelChange change;
    return AgentLevelInit.GetOriginal()(manager);
}

std::uintptr_t __fastcall H::hkAgentLevelShutdown(void* manager)
{
    CallbackGuard scope(ActiveCallbacks);
    AgentVoice::LevelChange change;
    return AgentLevelShutdown.GetOriginal()(manager);
}

std::int64_t __fastcall H::hkMusicBackground(CLegacyGameUI* ui)
{
    CallbackGuard scope(ActiveCallbacks);
    MusicKitChanger::MusicRequest request(ui);
    return MusicBackground.GetOriginal()(ui);
}

void __fastcall H::hkMusicEvent(void* instance, IGameEvent* event)
{
    CallbackGuard scope(ActiveCallbacks);
    MusicKitChanger::EventMusic replacement(event);
    MusicEvent.GetOriginal()(instance, event);
}

void __fastcall H::hkMusicCue(void* context, int cue, std::uint16_t kit, float nativeValue)
{
    CallbackGuard scope(ActiveCallbacks);
    MusicCue.GetOriginal()(context, cue, MusicKitChanger::CueKit(cue, kit), nativeValue);
}

char __fastcall H::hkKnifeInspect(C_CSWeaponBase* weapon)
{
    CallbackGuard scope(ActiveCallbacks);
    const auto context = KnifeAnimation::BeforeInspect(weapon);
    const char result = KnifeInspect.GetOriginal()(weapon);
    KnifeAnimation::AfterInspect(weapon, context, result);
    return result;
}

std::int64_t __fastcall H::hkKnifeReflect(WeaponGraphController* controller, C_CSWeaponBase* weapon)
{
    CallbackGuard scope(ActiveCallbacks);
    const auto context = KnifeAnimation::BeforeReflection(controller, weapon);
    const auto result = KnifeReflect.GetOriginal()(controller, weapon);
    KnifeAnimation::AfterReflection(controller, weapon, context);
    return result;
}

void H::Hooks::init()
{
    MH_Initialize();

    AgentVoice::Initialize();
    KnifeAnimation::Initialize();

    AgentLevelInit.Add(M::scan("client.dll", Patterns::AgentRulesLevelInit), reinterpret_cast<void*>(&hkAgentLevelInit));
    AgentLevelShutdown.Add(M::scan("client.dll", Patterns::AgentRulesLevelShutdown), reinterpret_cast<void*>(&hkAgentLevelShutdown));
    AgentVoiceStart.Add(M::scan("client.dll", Patterns::AgentVoiceStart), reinterpret_cast<void*>(&hkAgentVoiceStart));
    AgentRadioText.Add(M::scan("client.dll", Patterns::AgentRadioText), reinterpret_cast<void*>(&hkAgentRadioText));
    MusicBackground.Add(M::scan("client.dll", Patterns::UpdateMusicBackground), reinterpret_cast<void*>(&hkMusicBackground));
    MusicEvent.Add(M::scan("client.dll", Patterns::MusicEventHandler), reinterpret_cast<void*>(&hkMusicEvent));
    MusicCue.Add(M::scan("client.dll", Patterns::PlayMusicCue), reinterpret_cast<void*>(&hkMusicCue));
    KnifeInspect.Add(M::scan("client.dll", Patterns::KnifeInspect), reinterpret_cast<void*>(&hkKnifeInspect));
    KnifeReflect.Add(M::scan("client.dll", Patterns::KnifeReflect), reinterpret_cast<void*>(&hkKnifeReflect));
    FrameStageNotify.Add(M::scan("client.dll", Patterns::FrameStageNotify), reinterpret_cast<void*>(&hkFrameStageNotify));
    MouseInputEnabled.Add(M::GetVFunc<23U>(I::Input), reinterpret_cast<void*>(&hkMouseInputEnabled));
    IsRelativeMouseMode.Add(M::GetVFunc<76U>(I::InputSystem), reinterpret_cast<void*>(&hkIsRelativeMouseMode));

    // Хук LoadoutAPI.EquipItemInSlot — обратная синхронизация (инвентарь CS2 -> Config)
    if (void* loadoutEquip = GameInv::LoadoutEquipFunction())
    {
        if (MH_CreateHook(loadoutEquip, &hkLoadoutEquip, reinterpret_cast<LPVOID*>(&oLoadoutEquip)) == MH_OK)
            MH_EnableHook(loadoutEquip);
    }

    // Хук Panorama RunFrame — безопасная синхронизация инвентаря в главном потоке
    if (auto runPanorama = reinterpret_cast<void*>(M::scan("client.dll", Patterns::RunPanoramaScript)))
    {
        if (MH_CreateHook(runPanorama, &hkRunPanoramaScript, reinterpret_cast<LPVOID*>(&oRunPanoramaScript)) == MH_OK)
            MH_EnableHook(runPanorama);
    }
}

void H::Hooks::shutdown()
{
    auto restore = [](auto& hook)
        {
            if (hook.IsHooked())
                hook.Restore();
        };

    restore(AgentVoiceStart);
    restore(AgentRadioText);
    restore(AgentLevelInit);
    restore(AgentLevelShutdown);
    restore(MusicBackground);
    restore(MusicEvent);
    restore(MusicCue);
    restore(KnifeInspect);
    restore(KnifeReflect);
    restore(IsRelativeMouseMode);
    restore(MouseInputEnabled);
    restore(FrameStageNotify);

    Online::Shutdown();

    if (oLoadoutEquip)
    {
        if (void* addr = GameInv::LoadoutEquipFunction())
        {
            MH_DisableHook(addr);
            MH_RemoveHook(addr);
        }
        oLoadoutEquip = nullptr;
    }

    if (oRunPanoramaScript)
    {
        if (auto runPanorama = reinterpret_cast<void*>(M::scan("client.dll", Patterns::RunPanoramaScript)))
        {
            MH_DisableHook(runPanorama);
            MH_RemoveHook(runPanorama);
        }
        oRunPanoramaScript = nullptr;
    }
}