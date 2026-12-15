#include "music_kit_changer.h"

#include <Windows.h>
#include <atomic>
#include <cstdint>
#include <cstring>

#include "item_schema.h"
#include "music_kit_runtime.h"
#include "../../../cs2/datatypes/gameevent/igameevent.h"
#include "../../../cs2/entity/CCSPlayerController/CCSPlayerController.h"
#include "../../config/config.h"
#include "../../interfaces/CLegacyGameUI/CLegacyGameUI.h"
#include "../../interfaces/interfaces.h"

namespace
{
    constexpr int SelectionMusicCue = 12;
    constexpr int MatchFoundMusicCue = 15;
    constexpr int LoadingMusicCue = 16;
    constexpr std::uint16_t AutomaticMusicKit = 0xFFFF;

    std::atomic_bool g_ready{false};
    std::atomic_bool g_stopping{false};
    std::atomic_bool g_inventoryRestored{true};
    std::atomic_uint16_t g_requested{0};

    // Inventory and native calls belong to the client/UI thread.
    MusicKitRuntime::InventoryOverride g_inventory;

    bool CanOverrideMenuMusic()
    {
        return I::EngineClient && (!I::EngineClient->connected() || (I::LegacyGameUI && I::LegacyGameUI->IsMainMenu() && I::IsBackgroundMapActive()));
    }

    const MusicKitInfo* DesiredKit()
    {
        if (!g_ready.load(std::memory_order_acquire) || g_stopping.load(std::memory_order_acquire))
            return nullptr;

        return Skins::g_ItemSchema.GetMusicKit(g_requested.load(std::memory_order_acquire));
    }

    bool HasText(const char* text)
    {
        return text && *text;
    }
}

void MusicKitChanger::Initialize()
{
    g_stopping.store(false, std::memory_order_release);
    PublishSettings();
    g_ready.store(true, std::memory_order_release);
}

MusicKitChanger::MusicRequest::MusicRequest(CLegacyGameUI* instance)
{
    const auto* kit = DesiredKit();
    if (!instance || instance != I::LegacyGameUI || !instance->IsMainMenu() || !kit || !HasText(kit->nativeName) || !CanOverrideMenuMusic())
        return;

    if (HasText(instance->RequestedMusic) || HasText(instance->RequestedCategory) || instance->SavedPreviewMenuVolume != -1.0f)
        return;

    ui = instance;
    previous = ui->RequestedMusic;
    requested = kit->nativeName;
    // The updater retains the playing name. It must belong to the engine.
    ui->RequestedMusic = requested;
}

MusicKitChanger::MusicRequest::~MusicRequest()
{
    // Preserve a native reset or preview that takes ownership during update.
    if (ui && ui->RequestedMusic == requested && ui->SavedPreviewMenuVolume == -1.0f && !HasText(ui->RequestedCategory))
        ui->RequestedMusic = previous;
}

MusicKitChanger::EventMusic::EventMusic(IGameEvent* source)
{
    const auto* kit = DesiredKit();
    auto* local = kit ? I::GetLocalController() : nullptr;

    if (!source || !local || !local->IsLocalPlayer())
        return;

    const char* name = source->GetName();
    if (!name || std::strcmp(name, "round_mvp") != 0 || source->GetPlayerController("userid") != local)
        return;

    event = source;
    previous = event->GetInt(key, AutomaticMusicKit);
    event->SetInt(key, kit->id);
}

MusicKitChanger::EventMusic::~EventMusic()
{
    if (event)
        event->SetInt(key, previous);
}

std::uint16_t MusicKitChanger::CueKit(int cue, std::uint16_t musicKit)
{
    if ((cue == SelectionMusicCue || cue == MatchFoundMusicCue || cue == LoadingMusicCue) && musicKit == AutomaticMusicKit)
    {
        if (const auto* kit = DesiredKit())
            return static_cast<std::uint16_t>(kit->id);
    }

    return musicKit;
}

void MusicKitChanger::PublishSettings()
{
    auto id = MusicKitRuntime::NormalizeId(Config::GameLive().musicKitId);
    if (g_ready.load(std::memory_order_acquire) && !Skins::g_ItemSchema.GetMusicKit(id))
        id = 0;

    g_requested.store(Config::GameLive().enabled ? id : 0, std::memory_order_release);
}

void MusicKitChanger::UpdateInventory()
{
    if (!g_ready.load(std::memory_order_acquire))
        return;

    const bool inGame = I::EngineClient && I::EngineClient->connected() && I::EngineClient->in_game();
    auto* controller = inGame ? I::GetLocalController() : nullptr;
    auto* services = controller && controller->IsLocalPlayer() ? controller->m_pInventoryServices() : nullptr;

    if (!services)
    {
        g_inventory.Forget();
        g_inventoryRestored.store(true, std::memory_order_release);
        return;
    }

    const auto* kit = DesiredKit();
    auto& value = services->m_unMusicID();
    const auto next = g_inventory.Update(controller->handle().value(), reinterpret_cast<std::uintptr_t>(services), value, kit ? static_cast<std::uint16_t>(kit->id) : 0);

    if (value != next)
        value = next;

    g_inventoryRestored.store(!g_inventory.active, std::memory_order_release);
}

void MusicKitChanger::BeginShutdown()
{
    g_stopping.store(true, std::memory_order_release);
    g_requested.store(0, std::memory_order_release);
}

bool MusicKitChanger::IsRestored()
{
    return g_inventoryRestored.load(std::memory_order_acquire);
}

void MusicKitChanger::Shutdown()
{
    g_ready.store(false, std::memory_order_release);
}
