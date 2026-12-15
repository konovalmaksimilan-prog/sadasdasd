#include "skinchanger.h"
#include "../../../patterns.h"

#include "item_schema.h"
#include "agent_voice_changer.h"
#include "skin_application.h"
#include "econ_item_attribute_manager.h"
#include "glove_changer.h"
#include "knife_model_changer.h"
#include "weapon_cosmetics.h"

#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

#include <chadware2/utils/math/vector/vector.h>
#include "../../config/config.h"
#include "../../globals/globals.h"
#include "../../interfaces/interfaces.h"
#include "../../utils/memory/Interface/Interface.h"
#include "../../utils/memory/patternscan/patternscan.h"
#include <cs2/entity/C_CSPlayerPawn/C_CSPlayerPawn.h>
#include "../../config/config.h"

namespace
{
    constexpr int FORCE_UPDATE_FRAMES = 6;
    using AgentSetModelFn = void(__fastcall*)(void*, const char*);
    using AgentPrecacheFn = void*(__fastcall*)(void*, void*, const char*);
    using BufferStringInsertFn = const char*(__fastcall*)(void*, int, const char*, int, bool);
    using BufferStringPurgeFn = void(__fastcall*)(void*, int);

    struct CBufferString
    {
        int m_nLength = 0;
        int m_nAllocatedSize = static_cast<int>(0xC0000008u);

        union
        {
            char* m_pString;
            char m_szString[8];
        };

        CBufferString()
        {
            m_pString = nullptr;
        }
    };

    std::uint16_t g_activeAgentDefinition = 0;
    std::uint16_t g_failedAgentDefinition = 0;
    std::uintptr_t g_agentPawnAddress = 0;
    Team g_agentTeam = Team::UNASSIGNED;
    float g_agentSpawnTime = -1.0f;
    std::string g_originalAgentModel;
    bool g_agentCustomApplied = false;
    std::atomic_bool g_forceAgentUpdate{true};

    std::uint16_t g_lastAgentTargetDefinition = 0;
    int g_agentApplyAttempts = 0;
    std::uint16_t g_pendingAgentDefinition = 0;
    ULONGLONG g_defaultRestoredAtTick = 0;
    ULONGLONG g_lastDefaultModelCallTick = 0;
    constexpr const char* DEFAULT_T_AGENT_MODEL = "agents/models/tm_phoenix/tm_phoenix_varianta.vmdl";
    constexpr const char* DEFAULT_CT_AGENT_MODEL = "agents/models/ctm_sas/ctm_sas.vmdl";

    bool g_agentSwitchPending = false;
    ULONGLONG g_agentSwitchTime = 0;
    std::uint16_t g_queuedAgentDefinition = 0;
    constexpr ULONGLONG AGENT_SWITCH_RESET_MS = 500;
    enum class AgentSwitchState : int
    {
        Idle = 0,
        WaitOriginal,
        WaitTarget
    };

    AgentSwitchState g_agentSwitchState = AgentSwitchState::Idle;
    ULONGLONG g_agentSwitchStartTick = 0;
    ULONGLONG g_agentLastModelCallTick = 0;
    constexpr int MAX_AGENT_APPLY_ATTEMPTS = 50;
    constexpr ULONGLONG AGENT_MODEL_RETRY_MS = 50;
    constexpr ULONGLONG AGENT_ORIGINAL_SETTLE_MS = 50;
    // Completion state is owned by the FrameStageNotify thread.
    std::string g_completedAgentModel;
    bool g_agentGloveRefreshPending = true;

    bool IsErrorPlayerModelName(const std::string& modelName)
    {
        return modelName == "models/dev/error.vmdl" || modelName.ends_with("/error.vmdl");
    }

    AgentSetModelFn GetAgentSetModel()
    {
        const auto fn = M::ResolveCached([]
        {
            return reinterpret_cast<AgentSetModelFn>(M::scan("client.dll", Patterns::AgentSetModel));
        });
        return fn;
    }

    AgentPrecacheFn GetAgentPrecache()
    {
        const auto fn = M::ResolveCached([]
        {
            return reinterpret_cast<AgentPrecacheFn>(M::scan("resourcesystem.dll", Patterns::AgentPrecache));
        });
        return fn;
    }

    void* GetAgentResourceSystem()
    {
        void* resourceSystem = M::ResolveCached([]
        {
            return I::Get<void>("resourcesystem.dll", "ResourceSystem013");
        });
        return resourceSystem;
    }

    BufferStringInsertFn GetBufferStringInsert()
    {
        const auto fn = M::ResolveCached([]
        {
            const HMODULE tier0 = GetModuleHandleA("tier0.dll");
            return tier0 ? reinterpret_cast<BufferStringInsertFn>(GetProcAddress(tier0, "?Insert@CBufferString@@QEAAPEBDHPEBDH_N@Z")) : nullptr;
        });
        return fn;
    }

    BufferStringPurgeFn GetBufferStringPurge()
    {
        const auto fn = M::ResolveCached([]
        {
            const HMODULE tier0 = GetModuleHandleA("tier0.dll");
            return tier0 ? reinterpret_cast<BufferStringPurgeFn>(GetProcAddress(tier0, "?Purge@CBufferString@@QEAAXH@Z")) : nullptr;
        });
        return fn;
    }

    bool PrecacheAgentModel(const std::string& modelName)
    {
        if (modelName.empty())
            return false;

        void* resourceSystem = GetAgentResourceSystem();
        const auto precache = GetAgentPrecache();
        const auto insert = GetBufferStringInsert();

        if (!resourceSystem || !precache || !insert)
            return false;

        CBufferString names;
        insert(&names, 0, modelName.c_str(), -1, false);
        precache(resourceSystem, &names, "");

        if (const auto purge = GetBufferStringPurge())
            purge(&names, 0);

        return true;
    }

    const char* GetCurrentPlayerModelName(C_CSPlayerPawn* pawn)
    {
        if (!pawn)
            return nullptr;

        CGameSceneNode* sceneNode = pawn->m_pGameSceneNode();

        if (!sceneNode)
            return nullptr;

        CSkeletonInstance* skeleton = sceneNode->GetSkeletonInstance();

        if (!skeleton)
            return nullptr;

        C_ModelState* modelState = skeleton->m_model_state();

        if (!modelState)
            return nullptr;

        C_Model* model = modelState->m_model();

        if (!model || !model->perm_model_data.name || !*model->perm_model_data.name)
            return nullptr;

        return model->perm_model_data.name;
    }

    bool SetAgentModel(C_CSPlayerPawn* pawn, const char* modelName)
    {
        if (!pawn || !modelName || !*modelName)
            return false;

        const auto setModel = GetAgentSetModel();

        if (!setModel)
            return false;

        CCollisionProperty* collision = pawn->m_pCollision();
        Vector_t mins{};
        Vector_t maxs{};
        const bool preserveBounds = collision != nullptr;

        if (preserveBounds)
        {
            mins = collision->m_vecMins();
            maxs = collision->m_vecMaxs();
        }

        PrecacheAgentModel(modelName);
        setModel(pawn, modelName);

        collision = pawn->m_pCollision();

        if (preserveBounds && collision)
        {
            collision->m_vecMins() = mins;
            collision->m_vecMaxs() = maxs;
        }

        return true;
    }

    void ResetAgentRuntime()
    {
        g_agentPawnAddress = 0;
        g_agentTeam = Team::UNASSIGNED;
        g_agentSpawnTime = -1.0f;
        g_originalAgentModel.clear();
        g_agentCustomApplied = false;
        g_activeAgentDefinition = 0;
        g_failedAgentDefinition = 0;
        g_lastAgentTargetDefinition = 0;
        g_agentApplyAttempts = 0;
        g_completedAgentModel.clear();
        g_agentGloveRefreshPending = true;
        g_forceAgentUpdate.store(true, std::memory_order_release);
        g_defaultRestoredAtTick = 0;
        g_lastDefaultModelCallTick = 0;
        g_agentSwitchPending = false;
        g_agentSwitchTime = 0;
        g_queuedAgentDefinition = 0;
    }
    std::atomic_int g_updateFrames{FORCE_UPDATE_FRAMES};
    std::vector<CBaseHandle> g_lastWeaponHandles;
    std::unordered_map<std::uintptr_t, std::uint64_t> g_lastAppliedGunConfigHash;

    struct AppliedKeychainState
    {
        bool effective = false;
        int id = 0;
        int seed = 0;
        float offsetX = 0.0f;
        float offsetY = 0.0f;
        float offsetZ = 0.0f;
    };

    std::unordered_map<std::uintptr_t, AppliedKeychainState> g_lastAppliedKeychainState;

    struct PendingKeychainOperation
    {
        CBaseHandle weaponHandle{};
        AppliedKeychainState desired{};
    };

    std::unordered_map<std::uintptr_t, PendingKeychainOperation> g_pendingKeychainOperations;

    // UI edits and FrameStageNotify run on different threads; use a short lease.
    std::atomic_bool g_interactiveEditActive{false};
    std::atomic<std::uint64_t> g_interactiveEditHeartbeatMs{0};

    constexpr std::uint64_t INTERACTIVE_EDIT_LEASE_MS = 500;

    // Keep the previous preview frame while live custom material work settles.
    constexpr std::uint64_t PREVIEW_POST_UPDATE_SETTLE_MS = 500;
    std::atomic<std::uint64_t> g_previewBlockedUntilMs{0};

    std::uint64_t NowMilliseconds()
    {
        using namespace std::chrono;
        return static_cast<std::uint64_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
    }

    void ExtendPreviewUpdateBlock()
    {
        g_previewBlockedUntilMs.store(NowMilliseconds() + PREVIEW_POST_UPDATE_SETTLE_MS, std::memory_order_release);
    }

    bool HasLivePreviewUpdateTarget()
    {
        if (!I::EngineClient || !I::EngineClient->connected() || !I::EngineClient->in_game())
        {
            return false;
        }

        C_CSPlayerPawn* localPawn = g_ctx ? g_ctx->local_pawn : nullptr;
        return localPawn && localPawn->m_iHealth() > 0;
    }

    bool g_restoreKnifeAfterDefault = false;
    std::uint16_t g_restoreKnifeDefinition = 0;

    void ResetKnifeDefaultRefresh()
    {
        g_restoreKnifeAfterDefault = false;
        g_restoreKnifeDefinition = 0;
    }

    std::uint16_t GetTemporaryKnifeDefinition(std::uint16_t currentDefinition)
    {
        return currentDefinition == 500 ? 507 : 500;
    }

    C_CSWeaponBase* GetWeaponFromHandle(const CBaseHandle& handle)
    {
        if (!handle.valid() || !I::GameEntity || !I::GameEntity->Instance)
            return nullptr;

        return I::GameEntity->Instance->Get<C_CSWeaponBase>(handle.index());
    }

    C_EconItemView* GetWeaponItem(C_CSWeaponBase* weapon)
    {
        if (!weapon)
            return nullptr;

        C_AttributeContainer* attributeManager = weapon->m_AttributeManager();
        return attributeManager ? attributeManager->m_Item() : nullptr;
    }

    void ProcessKnife(C_CSWeaponBase* weapon, C_EconItemView* item, C_CSPlayerPawn* localPawn, bool forceUpdate, bool& didUpdate)
    {
        if (!weapon || !item || !localPawn)
            return;

        if (g_restoreKnifeAfterDefault)
        {
            const std::uint16_t restoreDefinition = g_restoreKnifeDefinition;

            ResetKnifeDefaultRefresh();

            if (restoreDefinition >= 500 && KnifeModelChanger::Apply(weapon, item, restoreDefinition))
            {
                SkinApplication::ClearHudWeaponIconFor(weapon);
                g_updateFrames.store(FORCE_UPDATE_FRAMES, std::memory_order_release);
                didUpdate = true;
            }

            return;
        }

        if (Config::GameLive().knifeDefinition < 500)
            return;

        const std::uint16_t targetDefinition = Config::GameLive().knifeDefinition;

        if (KnifeModelChanger::Apply(weapon, item, targetDefinition))
        {
            SkinApplication::ClearHudWeaponIconFor(weapon);
            g_updateFrames.store(FORCE_UPDATE_FRAMES, std::memory_order_release);
            didUpdate = true;
            return;
        }

        const auto configIt = Config::GameLive().knives.find(targetDefinition);
        const Config::item_skin_t* config = configIt != Config::GameLive().knives.end() ? &configIt->second : nullptr;

        if (!config || !config->enabled || config->paintKit <= 0)
        {
            const bool hadCustomPaint = weapon->m_nFallbackPaintKit() > 0;

            if (hadCustomPaint)
            {
                SkinApplication::ApplyDefault(weapon, item, localPawn, SkinApplication::ItemKind::Knife);

                const std::uint16_t temporaryDefinition = GetTemporaryKnifeDefinition(targetDefinition);

                if (KnifeModelChanger::Apply(weapon, item, temporaryDefinition))
                {
                    g_restoreKnifeAfterDefault = true;
                    g_restoreKnifeDefinition = targetDefinition;
                    g_updateFrames.store(FORCE_UPDATE_FRAMES, std::memory_order_release);
                }

                SkinApplication::ClearHudWeaponIconFor(weapon);
                didUpdate = true;
                return;
            }

            if (forceUpdate || !SkinApplication::IsDefaultState(weapon, item, SkinApplication::ItemKind::Knife))
            {
                SkinApplication::ApplyDefault(weapon, item, localPawn, SkinApplication::ItemKind::Knife);
                SkinApplication::ClearHudWeaponIconFor(weapon);
                didUpdate = true;
            }

            return;
        }

        if (!SkinApplication::NeedsUpdate(weapon, item, *config, forceUpdate, SkinApplication::ItemKind::Knife))
            return;

        SkinApplication::Apply(weapon, item, *config, localPawn, SkinApplication::ItemKind::Knife);
        SkinApplication::ClearHudWeaponIconFor(weapon);

        didUpdate = true;
    }

    bool HasCustomGunConfiguration(const Config::item_skin_t& config)
    {
        if (config.paintKit > 0)
            return true;

        if (config.statTrakEnabled)
            return true;

        if (!config.customName.empty())
            return true;

        return WeaponCosmetics::HasAny(config);
    }

    void HashByte(std::uint64_t& hash, std::uint8_t value)
    {
        constexpr std::uint64_t FNV_PRIME = 1099511628211ULL;
        hash ^= value;
        hash *= FNV_PRIME;
    }

    template <typename T>
    void HashPod(std::uint64_t& hash, const T& value)
    {
        const auto* bytes = reinterpret_cast<const std::uint8_t*>(&value);

        for (std::size_t i = 0; i < sizeof(T); ++i)
            HashByte(hash, bytes[i]);
    }

    void HashFloat(std::uint64_t& hash, float value)
    {
        const std::uint32_t bits = std::bit_cast<std::uint32_t>(value);
        HashPod(hash, bits);
    }

    AppliedKeychainState GetDesiredKeychainState(const Config::item_skin_t& config)
    {
        AppliedKeychainState state{};
        state.effective = config.keychain.enabled && config.keychain.id > 0;

        if (!state.effective)
            return state;

        state.id = config.keychain.id;
        state.seed = (std::clamp)(config.keychain.seed, 0, 100000);
        state.offsetX = config.keychain.offsetX;
        state.offsetY = config.keychain.offsetY;
        state.offsetZ = config.keychain.offsetZ;
        return state;
    }

    bool KeychainStatesEqual(const AppliedKeychainState& lhs, const AppliedKeychainState& rhs)
    {
        if (lhs.effective != rhs.effective)
            return false;

        if (!lhs.effective)
            return true;

        return lhs.id == rhs.id && lhs.seed == rhs.seed && lhs.offsetX == rhs.offsetX && lhs.offsetY == rhs.offsetY && lhs.offsetZ == rhs.offsetZ;
    }

    bool IsAppliedKeychainStateCurrent(std::uintptr_t weaponKey, const AppliedKeychainState& desired)
    {
        const auto it = g_lastAppliedKeychainState.find(weaponKey);

        if (it == g_lastAppliedKeychainState.end())
            return !desired.effective;

        return KeychainStatesEqual(it->second, desired);
    }

    void QueueKeychainState(const CBaseHandle& weaponHandle, C_CSWeaponBase* weapon, std::uintptr_t weaponKey, const Config::item_skin_t& config)
    {
        if (!weapon || !weaponHandle.valid())
            return;

        PendingKeychainOperation pending{};
        pending.weaponHandle = weaponHandle;
        pending.desired = GetDesiredKeychainState(config);

        // Rapid committed edits collapse to the newest desired state. Native
        // C_KeychainModule creation/destruction is deliberately not performed from
        // the pre original FRAME_NET_UPDATE_END skin pass.
        g_pendingKeychainOperations[weaponKey] = pending;
    }

    std::uint64_t ComputeGunConfigHash(const Config::item_skin_t& config)
    {
        constexpr std::uint64_t FNV_OFFSET_BASIS = 14695981039346656037ULL;

        std::uint64_t hash = FNV_OFFSET_BASIS;

        HashPod(hash, config.paintKit);
        HashPod(hash, config.seed);
        HashFloat(hash, config.wear);
        HashPod(hash, config.statTrakEnabled);
        HashPod(hash, config.statTrakKills);

        for (const char c : config.customName)
            HashByte(hash, static_cast<std::uint8_t>(c));

        HashByte(hash, 0xFF);

        for (const auto& sticker : config.stickers)
        {
            const bool effective = sticker.enabled && sticker.kit > 0;
            HashPod(hash, effective);

            if (!effective)
                continue;

            HashPod(hash, sticker.kit);
            HashFloat(hash, sticker.wear);
            HashFloat(hash, sticker.scale);
            HashFloat(hash, sticker.rotation);
            HashFloat(hash, sticker.offsetX);
            HashFloat(hash, sticker.offsetY);
        }

        const bool keychainEffective = config.keychain.enabled && config.keychain.id > 0;
        HashPod(hash, keychainEffective);

        if (keychainEffective)
        {
            HashPod(hash, config.keychain.id);
            HashPod(hash, config.keychain.seed);
            HashFloat(hash, config.keychain.offsetX);
            HashFloat(hash, config.keychain.offsetY);
            HashFloat(hash, config.keychain.offsetZ);
        }

        return hash;
    }

    void PruneAppliedKeychainState(const std::vector<CBaseHandle>& currentWeaponHandles)
    {
        for (auto it = g_lastAppliedKeychainState.begin(); it != g_lastAppliedKeychainState.end();)
        {
            bool stillPresent = false;

            for (const CBaseHandle& handle : currentWeaponHandles)
            {
                C_CSWeaponBase* weapon = GetWeaponFromHandle(handle);

                if (reinterpret_cast<std::uintptr_t>(weapon) == it->first)
                {
                    stillPresent = true;
                    break;
                }
            }

            if (stillPresent)
                ++it;
            else
                it = g_lastAppliedKeychainState.erase(it);
        }
        for (auto it = g_pendingKeychainOperations.begin(); it != g_pendingKeychainOperations.end();)
        {
            bool stillPresent = false;

            for (const CBaseHandle& handle : currentWeaponHandles)
            {
                C_CSWeaponBase* weapon = GetWeaponFromHandle(handle);

                if (reinterpret_cast<std::uintptr_t>(weapon) == it->first)
                {
                    stillPresent = true;
                    break;
                }
            }

            if (stillPresent)
                ++it;
            else
                it = g_pendingKeychainOperations.erase(it);
        }
    }

    void ProcessGun(const CBaseHandle& weaponHandle, C_CSWeaponBase* weapon, C_EconItemView* item, C_CSPlayerPawn* localPawn, std::uint16_t definitionIndex, bool forceUpdate, bool& didUpdate)
    {
        if (!weapon || !item || !localPawn)
            return;

        const std::uintptr_t weaponKey = reinterpret_cast<std::uintptr_t>(weapon);
        const auto configIt = Config::GameLive().weapons.find(definitionIndex);

        if (configIt == Config::GameLive().weapons.end())
        {
            const auto keychainIt = g_lastAppliedKeychainState.find(weaponKey);
            const bool hadKeychain =
                keychainIt != g_lastAppliedKeychainState.end() && keychainIt->second.effective;

            if (hadKeychain)
            {
                PendingKeychainOperation pending{};
                pending.weaponHandle = weaponHandle;
                pending.desired = AppliedKeychainState{};
                g_pendingKeychainOperations[weaponKey] = pending;

                SkinApplication::ApplyDefault(weapon, item, localPawn, SkinApplication::ItemKind::Weapon);
                SkinApplication::ClearHudWeaponIconFor(weapon);
                didUpdate = true;
            }

            g_lastAppliedGunConfigHash.erase(weaponKey);
            return;
        }

        const Config::item_skin_t& config = configIt->second;
        const AppliedKeychainState desiredKeychain = GetDesiredKeychainState(config);
        const bool keychainStateChanged = !IsAppliedKeychainStateCurrent(weaponKey, desiredKeychain);

        if (!config.enabled || !HasCustomGunConfiguration(config))
        {
            const auto keychainIt = g_lastAppliedKeychainState.find(weaponKey);
            const bool hadKeychain =
                keychainIt != g_lastAppliedKeychainState.end() && keychainIt->second.effective;

            if (hadKeychain)
            {
                PendingKeychainOperation pending{};
                pending.weaponHandle = weaponHandle;
                pending.desired = AppliedKeychainState{};
                g_pendingKeychainOperations[weaponKey] = pending;
            }

            if (forceUpdate || hadKeychain || !SkinApplication::IsDefaultState(weapon, item, SkinApplication::ItemKind::Weapon))
            {
                SkinApplication::ApplyDefault(weapon, item, localPawn, SkinApplication::ItemKind::Weapon);
                SkinApplication::ClearHudWeaponIconFor(weapon);
                didUpdate = true;
            }

            g_lastAppliedGunConfigHash.erase(weaponKey);
            return;
        }

        const std::uint64_t configHash = ComputeGunConfigHash(config);
        const auto hashIt = g_lastAppliedGunConfigHash.find(weaponKey);
        const bool cosmeticStateChanged =
            hashIt == g_lastAppliedGunConfigHash.end() ||
            hashIt->second != configHash;

        if (!cosmeticStateChanged && !keychainStateChanged && !SkinApplication::NeedsUpdate(weapon, item, config, forceUpdate, SkinApplication::ItemKind::Weapon))
        {
            return;
        }

        // Apply keychains after the normal attribute/material refresh has finished.
        if (desiredKeychain.effective || keychainStateChanged)
            QueueKeychainState(weaponHandle, weapon, weaponKey, config);

        SkinApplication::Apply(weapon, item, config, localPawn, SkinApplication::ItemKind::Weapon);
        SkinApplication::ClearHudWeaponIconFor(weapon);

        g_lastAppliedGunConfigHash[weaponKey] = configHash;
        didUpdate = true;
    }
}
const char* SkinChanger::ModelNameOf(C_CSPlayerPawn* pawn)
{
    return GetCurrentPlayerModelName(pawn);
}

bool SkinChanger::SetPawnModel(C_CSPlayerPawn* pawn, const char* modelName)
{
    return SetAgentModel(pawn, modelName);
}
void SkinChanger::Run()
{
    // ...

    C_CSPlayerPawn* localPawn = g_ctx ? g_ctx->local_pawn : nullptr;
    if (localPawn)
    {
        const Team team = localPawn->getTeam();
        if (team == Team::T || team == Team::CT)
        {
            const int side = (team == Team::CT) ? Config::TEAM_CT : Config::TEAM_T;
            if (Config::liveTeam.exchange(side, std::memory_order_relaxed) != side)
            {
                // Смена стороны: сбросить кэш применённых скинов и форс-обновить
                // Если в ChadWare2 есть SkinChanger::ForceUpdate() / g_updateFrames — вызвать здесь.
            }
        }
    }
    // Config values are intentionally allowed to change while the user drags a menu
    // control, but the actual held weapon is not regenerated until the edit commits.
    if (IsInteractiveEditActive())
        return;

    if (!Config::GameLive().enabled)
    {
        g_updateFrames.store(FORCE_UPDATE_FRAMES, std::memory_order_release);
        g_lastWeaponHandles.clear();
        g_lastAppliedGunConfigHash.clear();
        g_lastAppliedKeychainState.clear();
        g_pendingKeychainOperations.clear();
        ResetKnifeDefaultRefresh();
        return;
    }

    if (!localPawn || !I::GameEntity || !I::GameEntity->Instance || localPawn->m_iHealth() <= 0)
        return;

    CCSPlayer_WeaponServices* weaponServices = localPawn->m_pWeaponServices();

    if (!weaponServices)
        return;

    auto& weaponHandles = weaponServices->m_hMyWeapons();

    std::vector<CBaseHandle> currentWeaponHandles;
    currentWeaponHandles.reserve(weaponHandles.count());

    for (int i = 0; i < weaponHandles.count(); ++i)
    {
        const CBaseHandle handle = weaponHandles.element(i);

        if (handle.valid())
            currentWeaponHandles.emplace_back(handle);
    }

    if (currentWeaponHandles != g_lastWeaponHandles)
    {
        g_lastWeaponHandles = currentWeaponHandles;
        g_lastAppliedGunConfigHash.clear();
        PruneAppliedKeychainState(currentWeaponHandles);
        g_updateFrames.store(FORCE_UPDATE_FRAMES, std::memory_order_release);
        ResetKnifeDefaultRefresh();
    }

    const bool forceUpdate = g_updateFrames.load(std::memory_order_acquire) > 0;

    // Each forced application frame extends the preview quiet period. This means the
    // standalone preview starts only after the last live weapon refresh frame rather
    // than racing the same custom material pipeline.
    if (forceUpdate)
        ExtendPreviewUpdateBlock();

    bool didUpdate = false;

    for (const CBaseHandle& handle : currentWeaponHandles)
    {
        C_CSWeaponBase* weapon = GetWeaponFromHandle(handle);

        if (!weapon)
            continue;

        C_EconItemView* item = GetWeaponItem(weapon);

        if (!item)
            continue;

        const std::uint16_t definitionIndex = item->m_iItemDefinitionIndex();

        if (KnifeModelChanger::IsKnifeDefinition(definitionIndex))
        {
            ProcessKnife(weapon, item, localPawn, forceUpdate, didUpdate);
            continue;
        }

        ProcessGun(handle, weapon, item, localPawn, definitionIndex, forceUpdate, didUpdate);
    }

    if (didUpdate)
    {
        SkinApplication::RegenerateSkins();
        ExtendPreviewUpdateBlock();
    }

    if (forceUpdate)
        g_updateFrames.fetch_sub(1, std::memory_order_acq_rel);
}

void SkinChanger::RunAgentChanger()
{
    if (!I::EngineClient || !I::EngineClient->connected() || !I::EngineClient->in_game())
    {
        AgentVoice::Reset();
        ResetAgentRuntime();
        return;
    }

    C_CSPlayerPawn* localPawn = I::GetLocalPawn();
    AgentVoice::Frame(localPawn, Config::GameLive().enabled, Config::GameLive().agentDefinition);

    if (!localPawn || localPawn->m_iHealth() <= 0)
    {
        ResetAgentRuntime();
        return;
    }

    const std::uintptr_t pawnAddress = reinterpret_cast<std::uintptr_t>(localPawn);
    const Team team = localPawn->getTeam();
    const float spawnTime = localPawn->m_flLastSpawnTimeIndex();

    if (pawnAddress != g_agentPawnAddress || team != g_agentTeam || spawnTime != g_agentSpawnTime)
    {
        AgentVoice::Reset();
        g_agentPawnAddress = pawnAddress;
        g_agentTeam = team;
        g_agentSpawnTime = spawnTime;
        g_originalAgentModel.clear();
        g_agentCustomApplied = false;
        g_activeAgentDefinition = 0;
        g_failedAgentDefinition = 0;
        g_lastAgentTargetDefinition = 0;
        g_agentApplyAttempts = 0;
        g_completedAgentModel.clear();
        g_agentGloveRefreshPending = true;
        g_forceAgentUpdate.store(true, std::memory_order_release);
        g_defaultRestoredAtTick = 0;
        g_lastDefaultModelCallTick = 0;
        return;
    }

    const ULONGLONG now = GetTickCount64();

    // Если агент выключен — отменяем очередь
    if (!Config::GameLive().enabled && g_pendingAgentDefinition != 0)
        g_pendingAgentDefinition = 0;

    // Эмуляция нажатия "Use Default Agent": пока есть pending,
    // в конфиге держим 0, чтобы бэкенд сначала восстановил дефолтную модель.
    if (g_pendingAgentDefinition != 0)
        Config::GameLive().agentDefinition = 0;

    std::uint16_t targetDefinition = 0;
    if (Config::GameLive().enabled)
        targetDefinition = Config::GameLive().agentDefinition;

    const ItemDefinitionInfo* targetItem = targetDefinition != 0 ? Skins::g_ItemSchema.GetItem(targetDefinition) : nullptr;
    if (targetItem && (!targetItem->isAgent || !targetItem->hasUsableAgentModel || targetItem->modelName.empty()))
        targetItem = nullptr;

    const bool forceUpdate = g_forceAgentUpdate.exchange(false, std::memory_order_acq_rel);

    if (forceUpdate || targetDefinition != g_lastAgentTargetDefinition)
    {
        g_lastAgentTargetDefinition = targetDefinition;
        g_agentApplyAttempts = 0;
        g_failedAgentDefinition = 0;
        g_completedAgentModel.clear();
        g_agentGloveRefreshPending = true;
        g_lastDefaultModelCallTick = 0;
    }

    const char* currentModelPtr = GetCurrentPlayerModelName(localPawn);
    const std::string currentModel = currentModelPtr ? currentModelPtr : "";

    if (!g_completedAgentModel.empty() && g_completedAgentModel != currentModel)
    {
        g_completedAgentModel.clear();
        g_agentGloveRefreshPending = true;
    }

    if (!targetItem)
    {
        AgentVoice::Reset();

        if (g_agentCustomApplied && !g_originalAgentModel.empty() && (currentModel.empty() || g_originalAgentModel != currentModel))
        {
            g_completedAgentModel.clear();

            // Повторяем SetAgentModel(original) раз в 50 мс до 50 попыток (2.5с),
            // чтобы не спамить каждый кадр, пока лобби перестраивает модель.
            if ((g_lastDefaultModelCallTick == 0 || now - g_lastDefaultModelCallTick >= 50) && g_agentApplyAttempts < 50)
            {
                g_lastDefaultModelCallTick = now;
                g_agentGloveRefreshPending = true;
                SetAgentModel(localPawn, g_originalAgentModel.c_str());
                ++g_agentApplyAttempts;
            }

            const char* restoredModel = GetCurrentPlayerModelName(localPawn);
            if (!restoredModel || g_originalAgentModel != restoredModel)
            {
                if (g_agentApplyAttempts >= 50 && restoredModel && !IsErrorPlayerModelName(restoredModel))
                    g_originalAgentModel = restoredModel;
                else
                    return;
            }
        }

        g_agentCustomApplied = false;
        g_activeAgentDefinition = 0;
        g_agentApplyAttempts = 0;
        const char* restoredModel = GetCurrentPlayerModelName(localPawn);
        g_completedAgentModel = restoredModel ? restoredModel : "";

        // Дефолт восстановлен. Если есть отложенный выбор — ждём 500 мс,
        // чтобы лобби успокоилось, и затем применяем нового агента.
        if (g_pendingAgentDefinition != 0)
        {
            if (g_defaultRestoredAtTick == 0)
                g_defaultRestoredAtTick = now;

            if (now - g_defaultRestoredAtTick >= 500)
            {
                const std::uint16_t pending = g_pendingAgentDefinition;
                g_pendingAgentDefinition = 0;
                g_defaultRestoredAtTick = 0;
                Config::GameLive().agentDefinition = pending;
                AgentVoice::Reset();
                g_forceAgentUpdate.store(true, std::memory_order_release);
            }
        }
        return;
    }

    if (g_pendingAgentDefinition != 0)
    {
        g_pendingAgentDefinition = 0;
        g_defaultRestoredAtTick = 0;
    }

    if (!g_agentCustomApplied && g_originalAgentModel.empty() && !currentModel.empty() && targetItem->modelName != currentModel)
        g_originalAgentModel = currentModel;

    const bool needsApply = forceUpdate || currentModel.empty() || targetItem->modelName != currentModel;

    if (!needsApply)
    {
        g_agentCustomApplied = true;
        g_activeAgentDefinition = targetDefinition;
        g_agentApplyAttempts = 0;
        g_completedAgentModel = currentModel;
        AgentVoice::Applied(localPawn, *targetItem);
        return;
    }

    AgentVoice::Reset();
    if (g_failedAgentDefinition == targetDefinition || g_agentApplyAttempts >= 5)
    {
        g_completedAgentModel = currentModel;
        return;
    }

    g_completedAgentModel.clear();
    g_agentGloveRefreshPending = true;
    const std::string beforeModel = currentModel;
    const bool setResult = SetAgentModel(localPawn, targetItem->modelName.c_str());
    const char* afterModelPtr = GetCurrentPlayerModelName(localPawn);
    const std::string afterModel = afterModelPtr ? afterModelPtr : "";

    ++g_agentApplyAttempts;

    if (IsErrorPlayerModelName(afterModel))
    {
        std::string rollbackModel;

        if (!beforeModel.empty() && !IsErrorPlayerModelName(beforeModel))
            rollbackModel = beforeModel;
        else if (!g_originalAgentModel.empty() && !IsErrorPlayerModelName(g_originalAgentModel))
            rollbackModel = g_originalAgentModel;

        if (!rollbackModel.empty())
            SetAgentModel(localPawn, rollbackModel.c_str());

        g_failedAgentDefinition = targetDefinition;
        g_agentCustomApplied = g_activeAgentDefinition != 0;
        const char* restoredModel = GetCurrentPlayerModelName(localPawn);
        g_completedAgentModel = restoredModel ? restoredModel : "";
        return;
    }

    if (setResult && afterModel == targetItem->modelName)
    {
        g_agentCustomApplied = true;
        g_activeAgentDefinition = targetDefinition;
        g_agentApplyAttempts = 0;
        g_completedAgentModel = afterModel;
        AgentVoice::Applied(localPawn, *targetItem);
        return;
    }

    if (g_agentApplyAttempts >= 5)
        g_completedAgentModel = afterModel;
}

void SkinChanger::RunGloveChanger()
{
    if (!I::EngineClient || !I::EngineClient->connected() || !I::EngineClient->in_game())
        return;

    C_CSPlayerPawn* localPawn = I::GetLocalPawn();
    if (!localPawn || localPawn->m_iHealth() <= 0)
        return;

    const std::uint16_t targetDefinition = Config::GameLive().enabled ? Config::GameLive().agentDefinition : 0;
    if (reinterpret_cast<std::uintptr_t>(localPawn) != g_agentPawnAddress ||
        localPawn->getTeam() != g_agentTeam || localPawn->m_flLastSpawnTimeIndex() != g_agentSpawnTime ||
        targetDefinition != g_lastAgentTargetDefinition || g_forceAgentUpdate.load(std::memory_order_acquire) ||
        g_completedAgentModel.empty() || IsErrorPlayerModelName(g_completedAgentModel))
    {
        return;
    }

    const char* currentModel = GetCurrentPlayerModelName(localPawn);
    if (!currentModel || g_completedAgentModel != currentModel)
        return;

    if (g_agentGloveRefreshPending)
    {
        // Model changes mark this flag before SetModel returns. The world glove updater
        // consumes it later, and the HUD arms derive their gloves from that model.
        // Poll only at the existing game thread stage after its original callback.
        if (localPawn->m_bNeedToReApplyGloves())
            return;

        GloveChanger::ForceUpdate();
        g_agentGloveRefreshPending = false;
    }

    GloveChanger::Run(localPawn);
}

void SkinChanger::ForceAgentUpdate()
{
    g_forceAgentUpdate.store(true, std::memory_order_release);
}
void SkinChanger::QueueAgentSwitch(std::uint16_t newDefinition)
{
    g_pendingAgentDefinition = newDefinition;
    g_defaultRestoredAtTick = 0;
    g_lastDefaultModelCallTick = 0;
}

void SkinChanger::CancelPendingAgent()
{
    g_pendingAgentDefinition = 0;
    g_defaultRestoredAtTick = 0;
}

std::uint16_t SkinChanger::PendingAgent()
{
    return g_pendingAgentDefinition;
}
bool SkinChanger::IsAgentDefinitionRejected(std::uint16_t definitionIndex)
{
    (void)definitionIndex;
    return false;
}

void SkinChanger::PrecacheAgentModels()
{
    if (!Skins::g_ItemSchema.IsInitialized())
        return;

    for (const ItemDefinitionInfo& item : Skins::g_ItemSchema.GetItems())
    {
        if (item.isAgent && item.hasUsableAgentModel && !item.modelName.empty())
            PrecacheAgentModel(item.modelName);
    }
}

void SkinChanger::ProcessPendingKeychains()
{
    if (g_updateFrames.load(std::memory_order_acquire) > 0 || g_pendingKeychainOperations.empty())
        return;

    for (auto it = g_pendingKeychainOperations.begin(); it != g_pendingKeychainOperations.end();)
    {
        const std::uintptr_t weaponKey = it->first;
        const PendingKeychainOperation pending = it->second;
        C_CSWeaponBase* weapon = GetWeaponFromHandle(pending.weaponHandle);

        if (!weapon || reinterpret_cast<std::uintptr_t>(weapon) != weaponKey)
        {
            it = g_pendingKeychainOperations.erase(it);
            continue;
        }

        C_EconItemView* item = GetWeaponItem(weapon);

        if (!item)
        {
            it = g_pendingKeychainOperations.erase(it);
            continue;
        }

        const auto currentIt = g_lastAppliedKeychainState.find(weaponKey);
        const bool hadKeychain =
            currentIt != g_lastAppliedKeychainState.end() && currentIt->second.effective;

        bool completed = true;

        if (!pending.desired.effective)
        {
            if (hadKeychain)
            {
                weapon->AddKeyChainEntity();
                SkinApplication::RebuildHudKeychainAddon(weapon, g_ctx ? g_ctx->local_pawn : nullptr);
            }
        }
        else
        {
            if (hadKeychain)
                weapon->AddKeyChainEntity();

            completed = EconItemAttributeManager::SetKeychainId(item, pending.desired.id);

            if (completed)
            {
                weapon->AddKeyChainEntity();
                SkinApplication::RebuildHudKeychainAddon(weapon, g_ctx ? g_ctx->local_pawn : nullptr);
            }
        }

        if (completed)
            g_lastAppliedKeychainState[weaponKey] = pending.desired;

        it = g_pendingKeychainOperations.erase(it);
    }
}

void SkinChanger::SetInteractiveEditActive(bool active)
{
    if (active)
    {
        g_interactiveEditHeartbeatMs.store(NowMilliseconds(), std::memory_order_release);
        g_interactiveEditActive.store(true, std::memory_order_release);
        return;
    }

    g_interactiveEditActive.store(false, std::memory_order_release);
}

bool SkinChanger::IsInteractiveEditActive()
{
    if (!g_interactiveEditActive.load(std::memory_order_acquire))
        return false;

    const std::uint64_t heartbeat =
        g_interactiveEditHeartbeatMs.load(std::memory_order_acquire);

    const std::uint64_t now = NowMilliseconds();

    if (heartbeat == 0 || now - heartbeat > INTERACTIVE_EDIT_LEASE_MS)
    {
        g_interactiveEditActive.store(false, std::memory_order_release);
        return false;
    }

    return true;
}

bool SkinChanger::IsUpdatePending()
{
    // Main menu previews do not have a live weapon update to wait for.
    if (!HasLivePreviewUpdateTarget())
        return false;

    if (g_updateFrames.load(std::memory_order_acquire) > 0)
        return true;

    return NowMilliseconds() < g_previewBlockedUntilMs.load(std::memory_order_acquire);
}

void SkinChanger::ForceUpdate()
{
    g_updateFrames.store(FORCE_UPDATE_FRAMES, std::memory_order_release);
    g_lastAppliedGunConfigHash.clear();
    g_lastAppliedKeychainState.clear();
    g_pendingKeychainOperations.clear();
    ResetKnifeDefaultRefresh();
}

void SkinChanger::Reset()
{
    AgentVoice::Reset();
    g_interactiveEditActive.store(false, std::memory_order_release);
    g_interactiveEditHeartbeatMs.store(0, std::memory_order_release);
    g_previewBlockedUntilMs.store(0, std::memory_order_release);

    g_updateFrames.store(FORCE_UPDATE_FRAMES, std::memory_order_release);
    g_lastWeaponHandles.clear();
    g_lastAppliedGunConfigHash.clear();
    g_lastAppliedKeychainState.clear();
    g_pendingKeychainOperations.clear();
    ResetKnifeDefaultRefresh();
    ResetAgentRuntime();
    g_failedAgentDefinition = 0;
    GloveChanger::Reset();
}

std::vector<std::uint16_t> SkinChanger::GetOwnedWeaponDefinitionIndices()
{
    std::vector<std::uint16_t> result;

    if (!g_ctx || !g_ctx->local_pawn || !I::GameEntity || !I::GameEntity->Instance)
        return result;

    CCSPlayer_WeaponServices* weaponServices = g_ctx->local_pawn->m_pWeaponServices();

    if (!weaponServices)
        return result;

    const auto appendWeapon = [&](const CBaseHandle& handle)
    {
        C_CSWeaponBase* weapon = GetWeaponFromHandle(handle);

        if (!weapon)
            return;

        C_EconItemView* item = GetWeaponItem(weapon);

        if (!item)
            return;

        const std::uint16_t definitionIndex = item->m_iItemDefinitionIndex();

        if (KnifeModelChanger::IsKnifeDefinition(definitionIndex))
            return;

        const ItemDefinitionInfo* itemInfo = Skins::g_ItemSchema.GetItem(definitionIndex);

        if (!itemInfo || !itemInfo->isWeapon)
            return;

        if (std::find(result.begin(), result.end(), definitionIndex) == result.end())
            result.emplace_back(definitionIndex);
    };

    const CBaseHandle activeWeapon = weaponServices->m_hActiveWeapon();

    if (activeWeapon.valid())
        appendWeapon(activeWeapon);

    auto& weapons = weaponServices->m_hMyWeapons();

    for (int i = 0; i < weapons.count(); ++i)
    {
        const CBaseHandle handle = weapons.element(i);

        if (handle.valid() && handle != activeWeapon)
            appendWeapon(handle);
    }

    return result;
}
