#pragma once

#include <cstdint>

class C_CSPlayerPawn;
struct RadioTextMessage;
struct ItemDefinitionInfo;

namespace AgentVoice
{
    // Optional feature: failure never disables the model changer.
    void Initialize();
    std::uint32_t SoundEvent(std::uint32_t eventHash, int source, std::uint16_t seed);
    void ObserveRadio(const RadioTextMessage* message);

    class LevelChange
    {
    public:
        LevelChange();
        ~LevelChange();
        LevelChange(const LevelChange&) = delete;
        LevelChange& operator=(const LevelChange&) = delete;
    };

    void Shutdown();
    void Reset();
    void Update(); // Game thread: bounded native capture, independent of enabled state.
    void Prepare(); // Existing DLL management thread: owned-data preparation/cache warming.
    void Frame(C_CSPlayerPawn* pawn, bool enabled, unsigned short selectedDefinition);
    void Applied(C_CSPlayerPawn* pawn, const ItemDefinitionInfo& item);
}
