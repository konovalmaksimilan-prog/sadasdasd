#pragma once

#include <cstdint>
#include <string>
#include <vector>

class C_CSPlayerPawn;

// Lootline Online: players on the same server who run Lootline see each other's Lootline gun skins.
//
// No server of ours: CS2's own steam_api64.dll (ISteamNetworkingMessages, flat API) carries small packets between the
// players' Steam clients, relayed by Valve (ICE off: no IP address is ever shared with a peer). Every player in the match
// gets one hello (your equipped guns: definition, paint, seed, wear, StatTrak; your knife, gloves and agent); only
// Lootline players answer, the others' Steam drops it. A peer's skins go onto the guns that player owns (carried, or
// dropped: CS2 keeps the first owner on the gun) through the same SkinApplication::Apply your own guns use, their knife
// through KnifeModelChanger, their gloves through GloveChanger::ApplyTo, their agent through SkinChanger::SetPlayerModel
// (a T agent only on a T) - on your screen only. Never in a demo (Tick's inMatch: model swaps crash replays).
//
// v2 (2026-11-20): + knife, gloves, agent (v1 = guns only; the versions don't talk to each other).
// Test without a friend: Settings -> Lootline Online -> "My skins on bots".
namespace Online
{
    // FrameStageNotify FRAME_NET_UPDATE_END, after SkinChanger::Run (game thread). inMatch: a live match, not a demo.
    void Tick(C_CSPlayerPawn* localPawn, bool inMatch);
    // Unload (any thread): sessions closed, Steam's P2P settings back.
    void Shutdown();

    struct PeerView
    {
        std::string name;
        bool lootline = false;      // answered: runs Lootline Online
        int skins = 0;              // guns in their loadout
        bool knife = false;         // ... and a knife, gloves, an agent
        bool gloves = false;
        bool agent = false;
        int secondsAgo = -1;        // since their last packet (-1: never)
        std::string steam;          // no answer yet: Steam's session with them ("connecting", "connected"...), empty if unknown
    };

    // The menu (render thread): what Online sees now
    std::vector<PeerView> Peers();
    std::string Status();
}
