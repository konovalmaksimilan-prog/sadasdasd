#include "glove_changer.h"
#include "../../../patterns.h"
#include "skinchanger.h"

#include "econ_item_attribute_manager.h"
#include "item_schema.h"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <Windows.h>

#include "../../config/config.h"
#include "../../utils/memory/patternscan/patternscan.h"

#include "../../../cs2/entity/C_CSPlayerPawn/C_CSPlayerPawn.h"
#include "../../../cs2/entity/C_EconEntity/C_EconEntity.h"

namespace
{
    constexpr std::uint16_t DEFAULT_T_GLOVES = 5028;
    constexpr std::uint16_t DEFAULT_CT_GLOVES = 5029;

    constexpr std::uint8_t TEAM_T = 2;
    constexpr std::uint8_t TEAM_CT = 3;
    using SetBodyGroupFn = void(__fastcall*)(void*, const char*, unsigned int);

    std::atomic_bool g_forceUpdate{true};

    C_CSPlayerPawn* g_lastPawn = nullptr;

    std::uint16_t g_lastDefinition = 0;
    int g_lastPaintKit = -1;
    int g_lastSeed = -1;
    float g_lastWear = -1.0f;
    float g_lastSpawnTime = -1.0f;
    std::uint8_t g_lastTeam = 0xFF;

    bool g_appliedCustomGloves = false;

    SetBodyGroupFn GetSetBodyGroup()
    {
        const auto fn = M::ResolveCached([]
        {
            return reinterpret_cast<SetBodyGroupFn>(M::scan_absolute("client.dll", Patterns::GloveSetBodyGroup, 0x1));
        });
        return fn;
    }

    std::uint16_t GetDefaultGloveDefinition(std::uint8_t team)
    {
        if (team == TEAM_T)
            return DEFAULT_T_GLOVES;

        if (team == TEAM_CT)
            return DEFAULT_CT_GLOVES;

        return 0;
    }

    bool IsDefaultGloveDefinition(std::uint16_t definitionIndex)
    {
        return definitionIndex == DEFAULT_T_GLOVES || definitionIndex == DEFAULT_CT_GLOVES;
    }

    bool ApplyGloves(C_CSPlayerPawn* pawn, std::uint16_t definitionIndex, int paintKit, int seed, float wear)
    {
        if (!pawn || definitionIndex == 0)
            return false;

        C_EconItemView* item = pawn->m_EconGloves();

        if (!item)
            return false;

        const SetBodyGroupFn setBodyGroup = GetSetBodyGroup();

        if (!setBodyGroup)
            return false;

        if (!EconItemAttributeManager::Remove(item))
            return false;

        item->m_bInitialized() = false;

        item->m_iItemDefinitionIndex() = definitionIndex;
        item->m_bDisallowSOC() = false;
        item->m_bRestoreCustomMaterialAfterPrecache() = true;
        item->m_iItemIDHigh() = IsDefaultGloveDefinition(definitionIndex) ? 0u : 0xFFFFFFFFu;

        if (paintKit > 0)
        {
            // Native material creation resolves this ID to a shared schema paint kit.
            // Its name must retain engine-owned storage beyond DLL unload.
            EconItemAttributeManager::Create(item, paintKit, wear, seed, -1, 0);
        }

        __try
        {
            setBodyGroup(pawn, "first_or_third_person", 1);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            item->m_bInitialized() = true;
            return false;
        }

        item->m_bInitialized() = true;
        pawn->m_bNeedToReApplyGloves() = true;

        return true;
    }

    void ClearCachedState()
    {
        g_lastPawn = nullptr;
        g_lastDefinition = 0;
        g_lastPaintKit = -1;
        g_lastSeed = -1;
        g_lastWear = -1.0f;
        g_lastSpawnTime = -1.0f;
        g_lastTeam = 0xFF;
    }
}
bool GloveChanger::ApplyTo(C_CSPlayerPawn* pawn, int definition, int paintKit, int seed, float wear)
{
    // Если у тебя внутри glove_changer.cpp есть функция применения к произвольному pawn —
    // вызови её здесь с этими параметрами. Если только Run(localPawn) —
    // временно подставь параметры в Config::GameLive().gloveDefinition/gloves[definition]
    // или скопируй тело внутреннего ApplyGloves.
    return ApplyGloves(pawn, definition, paintKit, seed, wear); // подставь своё имя внутренней функции
}
void GloveChanger::Run(C_CSPlayerPawn* localPawn)
{
    if (!localPawn || localPawn->m_iHealth() <= 0)
        return;

    // Keep glove/model material regeneration consistent with weapons: continuous
    // menu drags commit once on release instead of rebuilding every frame.
    if (SkinChanger::IsInteractiveEditActive())
        return;

    const std::uint8_t team = localPawn->m_iTeamNum();
    const float spawnTime = localPawn->m_flLastSpawnTimeIndex();

    std::uint16_t definitionIndex = Config::GameLive().gloveDefinition;

    int paintKit = 0;
    int seed = 0;
    float wear = 0.0001f;

    bool customSelection = Config::GameLive().enabled && definitionIndex != 0;

    if (customSelection)
    {
        const ItemDefinitionInfo* itemInfo = Skins::g_ItemSchema.GetItem(definitionIndex);

        if (!itemInfo || !itemInfo->isGlove)
            customSelection = false;
    }

    if (customSelection)
    {
        const auto configIt = Config::GameLive().gloves.find(definitionIndex);

        if (configIt != Config::GameLive().gloves.end())
        {
            const Config::item_skin_t& config = configIt->second;

            if (config.enabled && config.paintKit > 0)
            {
                paintKit = config.paintKit;
                seed = (std::clamp)(config.seed, 0, 1000);
                wear = (std::clamp)(config.wear, 0.0001f, 1.0f);
            }
        }
    }
    else
    {
        if (!g_appliedCustomGloves)
            return;

        definitionIndex = GetDefaultGloveDefinition(team);

        if (definitionIndex == 0)
            return;
    }

    const bool stateChanged =
        localPawn != g_lastPawn ||
        definitionIndex != g_lastDefinition ||
        paintKit != g_lastPaintKit ||
        seed != g_lastSeed ||
        wear != g_lastWear ||
        spawnTime != g_lastSpawnTime ||
        team != g_lastTeam;

    if (!stateChanged && !g_forceUpdate.load(std::memory_order_acquire))
        return;

    if (!ApplyGloves(localPawn, definitionIndex, paintKit, seed, wear))
        return;

    g_lastPawn = localPawn;
    g_lastDefinition = definitionIndex;
    g_lastPaintKit = paintKit;
    g_lastSeed = seed;
    g_lastWear = wear;
    g_lastSpawnTime = spawnTime;
    g_lastTeam = team;

    g_appliedCustomGloves = customSelection;

    g_forceUpdate.store(false, std::memory_order_release);
}

void GloveChanger::ForceUpdate()
{
    g_forceUpdate.store(true, std::memory_order_release);
}

void GloveChanger::Reset()
{
    g_forceUpdate.store(true, std::memory_order_release);
    ClearCachedState();
    g_appliedCustomGloves = false;
}
