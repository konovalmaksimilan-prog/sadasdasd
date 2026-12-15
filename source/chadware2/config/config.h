#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <string>
#include <unordered_map>

namespace Config
{
    // Онлайн (P2P через Steam)
    inline bool onlineOn = true;
    inline bool onlineBots = true;
    // Команды: 0 = CT, 1 = T
    constexpr int TEAM_CT = 0;
    constexpr int TEAM_T = 1;

    struct ui_t
    {
        std::string themePreset = "__DEFAULT__";
    };
    inline ui_t ui{};

    struct skin_sticker_t
    {
        bool enabled = false;
        int kit = 0;
        float wear = 0.0f;
        float scale = 1.0f;
        float rotation = 0.0f;
        float offsetX = 0.0f;
        float offsetY = 0.0f;
    };

    struct skin_keychain_t
    {
        bool enabled = false;
        int id = 0;
        int seed = 0;
        float offsetX = 0.0f;
        float offsetY = 0.0f;
        float offsetZ = 0.0f;
    };

    struct item_skin_t
    {
        bool enabled = false;
        int paintKit = 0;
        int seed = 0;
        float wear = 0.0001f;
        bool statTrakEnabled = false;
        int statTrakKills = 0;
        std::string customName;
        std::array<skin_sticker_t, 5> stickers{};
        skin_keychain_t keychain{};
    };

    struct skin_changer_t
    {
        bool enabled = false;
        std::unordered_map<std::uint16_t, item_skin_t> weapons;
        std::uint16_t knifeDefinition = 0;
        std::unordered_map<std::uint16_t, item_skin_t> knives;
        std::uint16_t gloveDefinition = 0;
        std::unordered_map<std::uint16_t, item_skin_t> gloves;
        std::uint16_t agentDefinition = 0;
        int musicKitId = 0;
    };

    // Два независимых лоадаута: [TEAM_CT] и [TEAM_T]
    inline std::array<skin_changer_t, 2> loadouts{};

    // Текущая сторона игрока (обновляется в SkinChanger::Run / FrameStageNotify)
    inline std::atomic<int> liveTeam{ TEAM_CT };

    // Активный лоадаут текущей команды (используется вместо старого Config::GameLive())
    inline skin_changer_t& GameLive()
    {
        return loadouts[liveTeam.load(std::memory_order_relaxed) & 1];
    }

    inline skin_changer_t& GameLiveForTeam(int team)
    {
        return loadouts[team & 1];
    }

    // Бхоп (вынесено из вложенного namespace, чтобы работало Config::bhop)
    inline bool bhop = false;
    inline bool autoStrafe = false;
}