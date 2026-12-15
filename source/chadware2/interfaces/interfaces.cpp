#include "interfaces.h"

#include "../../patterns.h"
#include "../utils/memory/Interface/Interface.h"
#include "../utils/memory/patternscan/patternscan.h"
#include "../../cs2/entity/C_CSPlayerPawn/C_CSPlayerPawn.h"

namespace
{
    using LocalPawnFn = C_CSPlayerPawn*(__fastcall*)(int);
    using LocalControllerFn = CCSPlayerController*(__fastcall*)(int);
    LocalPawnFn g_localPawn = nullptr;
    LocalControllerFn g_localController = nullptr;
    CNetworkGameClient** g_networkGameClient = nullptr;
}

bool I::Interfaces::init()
{
    const HMODULE tier0Base = GetModuleHandleA("tier0.dll");

    if (!tier0Base)
        return false;

    EngineClient = I::Get<IEngineClient>("engine2.dll", "Source2EngineToClient00");
    GameEntity = I::Get<IGameResourceService>("engine2.dll", "GameResourceServiceClientV00");
    InputSystem = I::Get<void>("inputsystem.dll", "InputSystemVersion001");
    Source2Client = I::Get<CSource2Client>("client.dll", "Source2Client002");
    FileSystem = I::Get<IFileSystem>("filesystem_stdio.dll", "VFileSystem017");
    Localize = I::Get<ILocalize>("localize.dll", "Localize_001");
    LegacyGameUI = I::Get<CLegacyGameUI>("client.dll", "LegacyGameUI001");
    g_localPawn = reinterpret_cast<LocalPawnFn>(M::scan("client.dll", Patterns::GetLocalPawn));
    g_localController = reinterpret_cast<LocalControllerFn>(M::scan("client.dll", Patterns::GetLocalControllerByInternalId));
    EconItemViewSetOrAddAttributeValueByName = reinterpret_cast<decltype(EconItemViewSetOrAddAttributeValueByName)>(M::scan("client.dll", Patterns::EconItemViewSetOrAddAttributeValueByName));
    EconItemViewRemoveAttribute = reinterpret_cast<decltype(EconItemViewRemoveAttribute)>(M::scan("client.dll", Patterns::EconItemViewRemoveAttribute));

    if (auto* networkClient = M::scan("engine2.dll", Patterns::NetworkGameClientPointer))
        g_networkGameClient = reinterpret_cast<CNetworkGameClient**>(M::GetAbsoluteAddress(networkClient, 3));

    SoundOpSystem = I::Get<ISoundOpSystem>("soundsystem.dll", "SoundOpSystem001");
    ResponseRulesCache = I::Get<IResponseRulesCache>("scenefilecache.dll", "ResponseRulesCache001");

    if (auto* callback = M::scan("client.dll", Patterns::AgentRulesDump))
        ResponseManager = reinterpret_cast<IResponseSystemManager**>(M::GetAbsoluteAddress(callback + 4, 3));

    if (auto* wheel = M::scan("client.dll", Patterns::AgentWheelTable))
    {
        WheelBegin = reinterpret_cast<const ResponseRules::WheelRow*>(M::GetAbsoluteAddress(wheel, 3));
        WheelEnd = reinterpret_cast<const ResponseRules::WheelRow*>(M::GetAbsoluteAddress(wheel + 35, 3));
    }

    if (auto* registry = M::scan("client.dll", Patterns::AgentWeaponRegistry))
        WeaponRegistry = reinterpret_cast<WeaponDefinitionRegistry**>(M::GetAbsoluteAddress(registry + 15, 3));

    const auto inputPattern = M::FindPattern("client.dll", Patterns::InputPointer);
    if (inputPattern)
        Input = *reinterpret_cast<void**>(M::GetAbsoluteAddress(inputPattern, 0x3));

    ConstructUtlBuffer = reinterpret_cast<decltype(ConstructUtlBuffer)>(GetProcAddress(tier0Base, "??0CUtlBuffer@@QEAA@HHW4BufferFlags_t@0@@Z"));
    DetachUtlBufferMemory = reinterpret_cast<decltype(DetachUtlBufferMemory)>(GetProcAddress(tier0Base, "?DetachMemory@CUtlBuffer@@QEAAPEAXXZ"));
    MemAlloc = reinterpret_cast<decltype(MemAlloc)>(GetProcAddress(tier0Base, "MemAlloc_AllocFunc"));
    MemFree = reinterpret_cast<decltype(MemFree)>(GetProcAddress(tier0Base, "MemAlloc_FreeFunc"));
    SymbolString = reinterpret_cast<SymbolStringFn>(GetProcAddress(tier0Base, "?String@CUtlSymbolTable@@QEBAPEBDVCUtlSymbol@@@Z"));
    FindKey = reinterpret_cast<decltype(FindKey)>(GetProcAddress(tier0Base, "?FindKey@KeyValues@@QEBAPEBV1@PEBD@Z"));
    GetKeyValueString = reinterpret_cast<decltype(GetKeyValueString)>(GetProcAddress(tier0Base, "?Internal_GetString@CKeyValues_Data@@IEAAPEBDPEBDPEAD_K@Z"));

    return EngineClient && GameEntity && Input && InputSystem && Source2Client && FileSystem && Localize && ConstructUtlBuffer && DetachUtlBufferMemory && MemAlloc && MemFree;
}

C_CSPlayerPawn* I::GetLocalPawn()
{
    return g_localPawn ? g_localPawn(0) : nullptr;
}

bool I::HasLocalPawnAccessor()
{
    return g_localPawn != nullptr;
}

CCSPlayerController* I::GetLocalController()
{
    return g_localController ? g_localController(-1) : nullptr;
}

bool I::IsBackgroundMapActive()
{
    auto* client = g_networkGameClient ? *g_networkGameClient : nullptr;
    return client && client->IsFullySignedOn() && client->IsBackgroundMap();
}
