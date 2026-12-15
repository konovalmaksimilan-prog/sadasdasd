#pragma once

#include <cstdint>

#include "../../../cs2/datatypes/gameevent/igameevent.h"

struct CLegacyGameUI;

namespace MusicKitChanger
{
    void Initialize();
    std::uint16_t CueKit(int cue, std::uint16_t musicKit);

    class MusicRequest
    {
        CLegacyGameUI* ui = nullptr;
        const char* previous = nullptr;
        const char* requested = nullptr;

    public:
        explicit MusicRequest(CLegacyGameUI* instance);
        ~MusicRequest();
        MusicRequest(const MusicRequest&) = delete;
        MusicRequest& operator=(const MusicRequest&) = delete;
    };

    class EventMusic
    {
        IGameEvent* event = nullptr;
        CUtlStringToken key{"musickitid"};
        int previous = 0;

    public:
        explicit EventMusic(IGameEvent* source);
        ~EventMusic();
        EventMusic(const EventMusic&) = delete;
        EventMusic& operator=(const EventMusic&) = delete;
    };

    void PublishSettings();
    void UpdateInventory();
    void BeginShutdown();
    bool IsRestored();
    void Shutdown();
}
