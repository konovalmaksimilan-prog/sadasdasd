#pragma once

class C_CSPlayerPawn;
#include <cstdint>
#include <vector>

namespace SkinChanger
{
    const char* ModelNameOf(C_CSPlayerPawn* pawn);
    bool SetPawnModel(C_CSPlayerPawn* pawn, const char* modelName);
    void Run();
    void ForceUpdate();
    void RunAgentChanger();
    void RunGloveChanger();
    void ForceUpdate();
    void ForceAgentUpdate();
    bool IsAgentDefinitionRejected(std::uint16_t definitionIndex);
    void PrecacheAgentModels();
    void Reset();
    void QueueAgentSwitch(std::uint16_t newDefinition);
    void CancelPendingAgent();
    [[nodiscard]] std::uint16_t PendingAgent();
    // Hold live application until the current continuous UI edit is committed.
    void SetInteractiveEditActive(bool active);
    [[nodiscard]] bool IsInteractiveEditActive();
    [[nodiscard]] bool IsUpdatePending();
    void ProcessPendingKeychains();

    [[nodiscard]] std::vector<std::uint16_t> GetOwnedWeaponDefinitionIndices();
}
