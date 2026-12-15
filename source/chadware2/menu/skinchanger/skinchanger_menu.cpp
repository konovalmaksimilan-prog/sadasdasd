#include "skinchanger_menu.h"
#include "images/skin_images.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cfloat>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <unordered_set>
#include "../../features/skinchanger/agent_voice_changer.h"
#include "../../config/config.h"
#include "../../features/skinchanger/glove_changer.h"
#include "../../features/skinchanger/item_schema.h"
#include "../../features/skinchanger/music_kit_changer.h"
#include "../../features/skinchanger/skinchanger.h"
#include "../../features/skinchanger/sticker_placement.h"
#include "../../features/model_preview/model_preview.h"
#include "../../features/model_preview/model_preview_widget.h"

// Оружие, доступное только террористам (T)
static const std::unordered_set<std::uint16_t> tOnlyWeapons = {
    4,   // Glock-18
    7,   // AK-47
    11,  // G3SG1
    13,  // Galil AR
    17,  // MAC-10
    29,  // Sawed-Off
    30,  // Tec-9
    39   // SG 553
};

// Оружие, доступное только спецназу (CT)
static const std::unordered_set<std::uint16_t> ctOnlyWeapons = {
    3,   // Five-SeveN
    8,   // AUG
    10,  // FAMAS
    16,  // M4A4
    27,  // MAG-7
    32,  // P2000
    34,  // MP9
    38,  // SCAR-20
    60,  // M4A1-S
    61   // USP-S
};

int g_editTeam = Config::TEAM_CT;
Config::skin_changer_t* g_cfg = &Config::loadouts[Config::TEAM_CT];

#define cfg (*g_cfg)

namespace
{
    constexpr float SKIN_PREVIEW_SCALE = 1.15f;
    constexpr float ASSET_CARD_HEIGHT = 132.0f;
    constexpr int STICKER_CACHE_OVERSCAN_ROWS = 2;
    void QueueAgentSwitch(std::uint16_t newDefinition);
    void CancelPendingAgent();
    [[nodiscard]] std::uint16_t PendingAgent();
    struct StickerBrowserState
    {
        bool open = false;
        std::uint16_t weaponDefinition = 0;
        int slot = 0;
        std::string search;
        std::string appliedSearch;
        std::vector<const StickerKitInfo*> filtered;
        bool filterInitialized = false;
        bool resetScroll = false;
    };

    StickerBrowserState g_stickerBrowser;

    enum class WeaponCategory
    {
        Pistols = 0,
        Rifles,
        SniperRifles,
        SMGs,
        Shotguns,
        MachineGuns,
        Equipment,
        Other
    };

    struct CategoryInfo
    {
        WeaponCategory category;
        const char* name;
    };

    constexpr CategoryInfo kWeaponCategories[] =
    {
        { WeaponCategory::Pistols, "Pistols" },
        { WeaponCategory::Rifles, "Rifles" },
        { WeaponCategory::SniperRifles, "Sniper Rifles" },
        { WeaponCategory::SMGs, "SMGs" },
        { WeaponCategory::Shotguns, "Shotguns" },
        { WeaponCategory::MachineGuns, "Machine Guns" },
        { WeaponCategory::Equipment, "Equipment" }
    };

    bool IsWeaponAllowedForTeam(std::uint16_t definitionIndex, int team)
    {
        if (team == Config::TEAM_T)
            return ctOnlyWeapons.find(definitionIndex) == ctOnlyWeapons.end();

        if (team == Config::TEAM_CT)
            return tOnlyWeapons.find(definitionIndex) == tOnlyWeapons.end();

        return true;
    }

    std::string ToLower(std::string value)
    {
        std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c)
            {
                return static_cast<char>(std::tolower(c));
            });

        return value;
    }

    bool MatchesSearch(const std::string& search, const std::string& value)
    {
        if (search.empty())
            return true;

        return ToLower(value).find(ToLower(search)) != std::string::npos;
    }

    bool DisplayNameLess(const std::string& lhs, const std::string& rhs)
    {
        return ToLower(lhs) < ToLower(rhs);
    }

    std::string HumanizeInternalName(std::string value)
    {
        if (value.empty())
            return "Unknown";

        static constexpr const char* prefixes[] =
        {
            "weapon_",
            "cu_",
            "gs_",
            "hy_",
            "sp_",
            "am_",
            "aa_",
            "aq_",
            "an_",
            "so_",
            "ht_",
            "hye_",
            "cue_"
        };

        for (const char* prefix : prefixes)
        {
            if (value.rfind(prefix, 0) == 0)
            {
                value.erase(0, std::strlen(prefix));
                break;
            }
        }

        for (char& c : value)
        {
            if (c == '_' || c == '-')
                c = ' ';
        }

        bool upperNext = true;

        for (char& c : value)
        {
            if (c == ' ')
            {
                upperNext = true;
                continue;
            }

            if (upperNext)
            {
                c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                upperNext = false;
            }
        }

        return value;
    }

    const char* GetWeaponDisplayName(std::uint16_t definitionIndex)
    {
        switch (definitionIndex)
        {
        case 1: return "Desert Eagle";
        case 2: return "Dual Berettas";
        case 3: return "Five-SeveN";
        case 4: return "Glock-18";
        case 7: return "AK-47";
        case 8: return "AUG";
        case 9: return "AWP";
        case 10: return "FAMAS";
        case 11: return "G3SG1";
        case 13: return "Galil AR";
        case 14: return "M249";
        case 16: return "M4A4";
        case 17: return "MAC-10";
        case 19: return "P90";
        case 23: return "MP5-SD";
        case 24: return "UMP-45";
        case 25: return "XM1014";
        case 26: return "PP-Bizon";
        case 27: return "MAG-7";
        case 28: return "Negev";
        case 29: return "Sawed-Off";
        case 30: return "Tec-9";
        case 31: return "Zeus x27";
        case 32: return "P2000";
        case 33: return "MP7";
        case 34: return "MP9";
        case 35: return "Nova";
        case 36: return "P250";
        case 38: return "SCAR-20";
        case 39: return "SG 553";
        case 40: return "SSG 08";
        case 60: return "M4A1-S";
        case 61: return "USP-S";
        case 63: return "CZ75-Auto";
        case 64: return "R8 Revolver";
        default: return nullptr;
        }
    }

    const char* GetKnifeDisplayName(std::uint16_t definitionIndex)
    {
        switch (definitionIndex)
        {
        case 500: return "Bayonet";
        case 503: return "Classic Knife";
        case 505: return "Flip Knife";
        case 506: return "Gut Knife";
        case 507: return "Karambit";
        case 508: return "M9 Bayonet";
        case 509: return "Huntsman Knife";
        case 512: return "Falchion Knife";
        case 514: return "Bowie Knife";
        case 515: return "Butterfly Knife";
        case 516: return "Shadow Daggers";
        case 517: return "Paracord Knife";
        case 518: return "Survival Knife";
        case 519: return "Ursus Knife";
        case 520: return "Navaja Knife";
        case 521: return "Nomad Knife";
        case 522: return "Stiletto Knife";
        case 523: return "Talon Knife";
        case 525: return "Skeleton Knife";
        case 526: return "Kukri Knife";
        default: return nullptr;
        }
    }

    const char* GetGloveDisplayName(std::uint16_t definitionIndex)
    {
        switch (definitionIndex)
        {
        case 4725: return "Broken Fang Gloves";
        case 5027: return "Bloodhound Gloves";
        case 5030: return "Sport Gloves";
        case 5031: return "Driver Gloves";
        case 5032: return "Hand Wraps";
        case 5033: return "Moto Gloves";
        case 5034: return "Specialist Gloves";
        case 5035: return "Hydra Gloves";
        default: return nullptr;
        }
    }

    std::string GetItemDisplayName(const ItemDefinitionInfo& item)
    {
        if (item.isKnife)
        {
            if (const char* name = GetKnifeDisplayName(item.definitionIndex))
                return name;
        }

        if (item.isGlove)
        {
            if (const char* name = GetGloveDisplayName(item.definitionIndex))
                return name;
        }

        if (item.isAgent && !item.displayName.empty())
            return item.displayName;

        if (const char* name = GetWeaponDisplayName(item.definitionIndex))
            return name;

        return HumanizeInternalName(item.itemName);
    }

    std::string GetPaintKitDisplayName(const PaintKitInfo& paintKit)
    {
        if (paintKit.id == 0)
            return "Default";

        switch (paintKit.id)
        {
        case 415: return "Doppler - Ruby";
        case 416: return "Doppler - Sapphire";
        case 417: return "Doppler - Black Pearl";
        case 418: return "Doppler - Phase 1";
        case 419: return "Doppler - Phase 2";
        case 420: return "Doppler - Phase 3";
        case 421: return "Doppler - Phase 4";
        case 568: return "Gamma Doppler - Emerald";
        case 569: return "Gamma Doppler - Phase 1";
        case 570: return "Gamma Doppler - Phase 2";
        case 571: return "Gamma Doppler - Phase 3";
        case 572: return "Gamma Doppler - Phase 4";
        case 1119: return "Gamma Doppler - Emerald";
        case 1120: return "Gamma Doppler - Phase 1";
        case 1121: return "Gamma Doppler - Phase 2";
        case 1122: return "Gamma Doppler - Phase 3";
        case 1123: return "Gamma Doppler - Phase 4";
        default:
            break;
        }

        if (!paintKit.displayName.empty())
            return paintKit.displayName;

        return HumanizeInternalName(paintKit.name);
    }

    const std::string& GetStickerDisplayName(const StickerKitInfo& sticker)
    {
        return sticker.displayName;
    }

    const std::vector<const StickerKitInfo*>& GetAlphabeticalStickerKits()
    {
        static std::vector<const StickerKitInfo*> sorted;
        static const StickerKitInfo* cachedData = nullptr;
        static std::size_t cachedSize = 0;

        const auto& stickers = Skins::g_ItemSchema.GetStickerKits();
        const StickerKitInfo* data = stickers.empty() ? nullptr : stickers.data();

        if (cachedData == data && cachedSize == stickers.size())
            return sorted;

        sorted.clear();
        sorted.reserve(stickers.size());

        for (const StickerKitInfo& sticker : stickers)
            sorted.emplace_back(&sticker);

        std::sort(sorted.begin(), sorted.end(), [](const StickerKitInfo* lhs, const StickerKitInfo* rhs)
            {
                if (!lhs || !rhs)
                    return lhs != nullptr;

                return lhs->sortName < rhs->sortName;
            });

        cachedData = data;
        cachedSize = stickers.size();
        return sorted;
    }

    WeaponCategory GetWeaponCategory(const ItemDefinitionInfo& item)
    {
        if (item.itemName == "weapon_taser")
            return WeaponCategory::Equipment;

        const std::string& type = item.typeName;

        if (type.find("Pistol") != std::string::npos)
            return WeaponCategory::Pistols;

        if (type.find("Sniper") != std::string::npos)
            return WeaponCategory::SniperRifles;

        if (type.find("Rifle") != std::string::npos)
            return WeaponCategory::Rifles;

        if (type.find("SubMachinegun") != std::string::npos || type.find("SMG") != std::string::npos)
            return WeaponCategory::SMGs;

        if (type.find("Shotgun") != std::string::npos)
            return WeaponCategory::Shotguns;

        if (type.find("Machinegun") != std::string::npos || type.find("MachineGun") != std::string::npos)
            return WeaponCategory::MachineGuns;

        return WeaponCategory::Other;
    }

    void DrawImagePlaceholder(const ImVec2& min, const ImVec2& max)
    {
        ImDrawList* draw = ImGui::GetWindowDrawList();

        ImVec4 bg = ImGui::GetStyleColorVec4(ImGuiCol_FrameBg);
        bg.w *= 0.65f;

        draw->AddRectFilled(min, max, ImGui::GetColorU32(bg), 6.0f);
        draw->AddRect(min, max, ImGui::GetColorU32(ImGuiCol_Border), 6.0f);

        DrawCenteredIcon(
            draw,
            ImGui::GetFont(),
            ImGui::GetFontSize() * 1.35f,
            ICON_SKINS,
            min,
            max,
            ImGui::GetColorU32(ImGuiCol_TextDisabled));
    }

    void DrawAssetImage(const SkinImages::Image* image, const ImVec2& min, const ImVec2& max, float imageScale = 1.0f)
    {
        if (!image || !image->texture || image->width == 0 || image->height == 0)
        {
            DrawImagePlaceholder(min, max);
            return;
        }

        ImDrawList* draw = ImGui::GetWindowDrawList();

        ImVec4 bg = ImGui::GetStyleColorVec4(ImGuiCol_FrameBg);
        bg.w *= 0.65f;

        draw->AddRectFilled(min, max, ImGui::GetColorU32(bg), 6.0f);

        const float availableWidth = max.x - min.x - 10.0f;
        const float availableHeight = max.y - min.y - 10.0f;
        const float imageWidth = static_cast<float>(image->width);
        const float imageHeight = static_cast<float>(image->height);
        const float scale = (std::min)(availableWidth / imageWidth, availableHeight / imageHeight) * imageScale;

        const ImVec2 drawSize(imageWidth * scale, imageHeight * scale);
        const ImVec2 drawMin(
            min.x + ((max.x - min.x) - drawSize.x) * 0.5f,
            min.y + ((max.y - min.y) - drawSize.y) * 0.5f);
        const ImVec2 drawMax(drawMin.x + drawSize.x, drawMin.y + drawSize.y);

        draw->PushClipRect(min, max, true);
        draw->AddImage(reinterpret_cast<ImTextureID>(image->texture), drawMin, drawMax);
        draw->PopClipRect();

        draw->AddRect(min, max, ImGui::GetColorU32(ImGuiCol_Border), 6.0f);
    }

    std::string TruncateCardText(const std::string& text, float maxWidth)
    {
        if (text.empty() || maxWidth <= 0.0f)
            return {};

        if (ImGui::CalcTextSize(text.c_str()).x <= maxWidth)
            return text;

        constexpr const char* ELLIPSIS = "...";

        if (ImGui::CalcTextSize(ELLIPSIS).x >= maxWidth)
            return ELLIPSIS;

        const char* begin = text.data();
        const char* end = begin + text.size();
        const char* cursor = begin;
        const char* lastFit = begin;

        while (cursor < end)
        {
            const char* next = cursor + 1;

            while (next < end && (static_cast<unsigned char>(*next) & 0xC0) == 0x80)
                ++next;

            std::string candidate(begin, next);
            candidate += ELLIPSIS;

            if (ImGui::CalcTextSize(candidate.c_str()).x > maxWidth)
                break;

            lastFit = next;
            cursor = next;
        }

        std::string result(begin, lastFit);

        while (!result.empty() && result.back() == ' ')
            result.pop_back();

        result += ELLIPSIS;
        return result;
    }

    bool AssetCard(
        const char* id,
        const std::string& title,
        const std::string& subtitle,
        bool selected,
        float width,
        const SkinImages::Image* image = nullptr,
        float imageScale = 1.0f)
    {
        ImGui::PushID(id);

        constexpr float padding = 7.0f;
        constexpr float imageHeight = 76.0f;

        ImGui::InvisibleButton("##AssetCard", ImVec2(width, ASSET_CARD_HEIGHT));

        // Keep layout and item registration for clipped cards, but skip drawing.
        if (!ImGui::IsItemVisible())
        {
            ImGui::PopID();
            return false;
        }

        const bool hovered = ImGui::IsItemHovered();
        const bool pressed = ImGui::IsItemClicked(ImGuiMouseButton_Left);

        ImDrawList* draw = ImGui::GetWindowDrawList();

        const ImVec2 min = ImGui::GetItemRectMin();
        const ImVec2 max = ImGui::GetItemRectMax();

        ImVec4 bg;

        if (selected)
            bg = ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive);
        else if (hovered)
            bg = ImGui::GetStyleColorVec4(ImGuiCol_ButtonHovered);
        else
        {
            bg = ImGui::GetStyleColorVec4(ImGuiCol_FrameBg);
            bg.w *= 0.70f;
        }

        draw->AddRectFilled(min, max, ImGui::GetColorU32(bg), 8.0f);
        draw->AddRect(min, max, ImGui::GetColorU32(selected ? ImGuiCol_ButtonActive : ImGuiCol_Border), 8.0f);

        const ImVec2 imageMin(min.x + padding, min.y + padding);
        const ImVec2 imageMax(max.x - padding, min.y + padding + imageHeight);

        DrawAssetImage(image, imageMin, imageMax, imageScale);

        const float textWidth = (max.x - min.x) - padding * 2.0f;
        const std::string visibleTitle = TruncateCardText(title, textWidth);
        const ImVec2 titleSize = ImGui::CalcTextSize(visibleTitle.c_str());
        const float titleX = min.x + ((max.x - min.x) - titleSize.x) * 0.5f;

        draw->PushClipRect(ImVec2(min.x + padding, imageMax.y + 5.0f), ImVec2(max.x - padding, max.y), true);
        draw->AddText(ImVec2(titleX, imageMax.y + 5.0f), ImGui::GetColorU32(ImGuiCol_Text), visibleTitle.c_str());

        if (!subtitle.empty())
        {
            const std::string visibleSubtitle = TruncateCardText(subtitle, textWidth);
            const ImVec2 subtitleSize = ImGui::CalcTextSize(visibleSubtitle.c_str());
            const float subtitleX = min.x + ((max.x - min.x) - subtitleSize.x) * 0.5f;

            draw->AddText(ImVec2(subtitleX, imageMax.y + 24.0f), ImGui::GetColorU32(ImGuiCol_TextDisabled), visibleSubtitle.c_str());
        }

        draw->PopClipRect();

        if (hovered)
        {
            ImGui::BeginTooltip();
            ImGui::TextUnformatted(title.c_str());

            if (!subtitle.empty())
                ImGui::TextDisabled("%s", subtitle.c_str());

            ImGui::EndTooltip();
        }

        ImGui::PopID();
        return pressed;
    }

    template <typename T, typename DrawFn>
    void RenderAssetGrid(const char* id, const std::vector<T>& entries, DrawFn drawFn)
    {
        if (entries.empty())
            return;

        const float spacing = ImGui::GetStyle().ItemSpacing.x;
        constexpr float desiredWidth = 145.0f;

        const float available = ImGui::GetContentRegionAvail().x;
        const int columns = (std::max)(1, static_cast<int>((available + spacing) / (desiredWidth + spacing)));
        const float cardWidth = (available - spacing * static_cast<float>(columns - 1)) / static_cast<float>(columns);

        ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(spacing * 0.5f, spacing * 0.5f));

        if (ImGui::BeginTable(id, columns, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_NoSavedSettings))
        {
            for (const T& entry : entries)
            {
                ImGui::TableNextColumn();
                drawFn(entry, cardWidth);
            }

            ImGui::EndTable();
        }

        ImGui::PopStyleVar();
    }

    void RenderSearchBox(const char* id, std::string& search, const char* hint)
    {
        ImGui::PushID(id);
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputTextWithHint("##Search", hint, &search);
        ImGui::PopID();
    }

    void RenderMutedWrappedText(const char* text)
    {
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(text);
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
    }

    bool RenderItemSettings(const char* cardId, Config::item_skin_t& skin, bool showStatTrak = true, bool showCustomName = true)
    {
        bool changed = false;

        if (MenuUI::BeginCard(cardId, "Item Settings"))
        {
            if (showStatTrak)
            {
                ImGui::PushID("StatTrakRow");

                if (ImGui::Checkbox("StatTrak", &skin.statTrakEnabled))
                    changed = true;

                ImGui::SameLine();

                const float killsLabelWidth = ImGui::CalcTextSize("Kills").x;
                constexpr float killsInputWidth = 100.0f;
                const float killsStart = MenuUI::RightAlignedControlX(killsLabelWidth + ImGui::GetStyle().ItemInnerSpacing.x + killsInputWidth);

                ImGui::SetCursorPosX(killsStart);
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted("Kills");
                ImGui::SameLine();
                ImGui::SetNextItemWidth(killsInputWidth);
                ImGui::BeginDisabled(!skin.statTrakEnabled);

                if (ImGui::InputInt("##Kills", &skin.statTrakKills, 1, 100))
                {
                    skin.statTrakKills = (std::max)(0, skin.statTrakKills);
                    changed = true;
                }

                ImGui::EndDisabled();
                ImGui::PopID();
            }

            if (showCustomName)
            {
                ImGui::TextUnformatted("Custom Name");
                ImGui::SetNextItemWidth(-FLT_MIN);

                if (ImGui::InputText("##CustomName", &skin.customName))
                {
                    if (skin.customName.size() > 160)
                        skin.customName.resize(160);

                    changed = true;
                }
            }

            if (ImGui::BeginTable("##WearSeedRow", 2, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_NoSavedSettings))
            {
                ImGui::TableSetupColumn("##WearColumn", ImGuiTableColumnFlags_WidthStretch, 1.0f);
                ImGui::TableSetupColumn("##SeedColumn", ImGuiTableColumnFlags_WidthStretch, 1.0f);
                ImGui::TableNextRow();

                ImGui::TableSetColumnIndex(0);

                ImGui::TextUnformatted("Wear / Float");
                ImGui::SetNextItemWidth(-FLT_MIN);

                if (ImGui::SliderFloat("##Wear", &skin.wear, 0.0001f, 1.0f, "%.6f"))
                    changed = true;

                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted("Pattern Seed");
                ImGui::SetNextItemWidth(-FLT_MIN);

                if (ImGui::InputInt("##Seed", &skin.seed))
                {
                    skin.seed = std::clamp(skin.seed, 0, 1000);
                    changed = true;
                }

                ImGui::EndTable();
            }
        }

        MenuUI::EndCard();

        if (changed)
            skin.enabled = true;

        return changed;
    }

    void OpenStickerBrowser(std::uint16_t weaponDefinition, int slot)
    {
        if (g_stickerBrowser.weaponDefinition != weaponDefinition)
        {
            g_stickerBrowser.search.clear();
            g_stickerBrowser.appliedSearch.clear();
            g_stickerBrowser.filtered.clear();
            g_stickerBrowser.filterInitialized = false;
            g_stickerBrowser.resetScroll = true;
        }

        g_stickerBrowser.open = true;
        g_stickerBrowser.weaponDefinition = weaponDefinition;
        g_stickerBrowser.slot = slot;
    }

    void CloseStickerBrowser()
    {
        g_stickerBrowser.open = false;
        g_stickerBrowser.filtered.clear();
        g_stickerBrowser.filterInitialized = false;
        g_stickerBrowser.resetScroll = false;
        SkinImages::ClearStickerCache();
    }

    void RefreshStickerFilter()
    {
        if (g_stickerBrowser.filterInitialized && g_stickerBrowser.appliedSearch == g_stickerBrowser.search)
            return;

        g_stickerBrowser.appliedSearch = g_stickerBrowser.search;
        g_stickerBrowser.filtered.clear();
        g_stickerBrowser.filterInitialized = true;

        const auto& sorted = GetAlphabeticalStickerKits();
        const std::string search = ToLower(g_stickerBrowser.search);
        g_stickerBrowser.filtered.reserve(sorted.size());

        for (const StickerKitInfo* sticker : sorted)
        {
            if (!sticker)
                continue;

            if (!search.empty() && sticker->searchText.find(search) == std::string::npos)
                continue;

            g_stickerBrowser.filtered.emplace_back(sticker);
        }
    }

    bool RenderVirtualStickerGrid(const std::vector<const StickerKitInfo*>& entries, int selectedKit, int& selectedKitOut)
    {
        selectedKitOut = selectedKit;

        if (entries.empty())
        {
            SkinImages::ClearStickerCache();
            RenderMutedWrappedText("No stickers match the current search.");
            return false;
        }

        const ImGuiStyle& style = ImGui::GetStyle();
        const float spacingX = style.ItemSpacing.x;
        const float spacingY = style.ItemSpacing.y;
        constexpr float desiredWidth = 145.0f;

        const float childHeight = (std::max)(280.0f, ImGui::GetContentRegionAvail().y);

        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6.0f, 6.0f));
        const bool visible = ImGui::BeginChild("##StickerGridViewport", ImVec2(0.0f, childHeight), ImGuiChildFlags_Borders, ImGuiWindowFlags_NoNavFocus);

        bool changed = false;

        if (visible)
        {
            if (g_stickerBrowser.resetScroll)
            {
                ImGui::SetScrollY(0.0f);
                g_stickerBrowser.resetScroll = false;
            }

            const float available = ImGui::GetContentRegionAvail().x;
            const int columns = (std::max)(1, static_cast<int>((available + spacingX) / (desiredWidth + spacingX)));
            const float cardWidth = (available - spacingX * static_cast<float>(columns - 1)) / static_cast<float>(columns);
            const float rowStride = ASSET_CARD_HEIGHT + spacingY;
            const int rowCount = static_cast<int>((entries.size() + static_cast<std::size_t>(columns) - 1) / static_cast<std::size_t>(columns));

            const float scrollY = ImGui::GetScrollY();
            const float viewportHeight = ImGui::GetWindowHeight() - style.WindowPadding.y * 2.0f;
            const int lastRow = (std::max)(0, rowCount - 1);
            const int viewportFirstRow = static_cast<int>(std::floor(scrollY / rowStride));
            const int viewportLastRow = static_cast<int>(std::floor((scrollY + viewportHeight) / rowStride));
            const int firstVisibleRow = std::clamp(viewportFirstRow, 0, lastRow);
            const int lastVisibleRow = std::clamp(viewportLastRow, firstVisibleRow, lastRow);
            const int firstCacheRow = (std::max)(0, firstVisibleRow - STICKER_CACHE_OVERSCAN_ROWS);
            const int lastCacheRow = (std::min)(rowCount - 1, lastVisibleRow + STICKER_CACHE_OVERSCAN_ROWS);

            std::vector<const StickerKitInfo*> cacheWindow;
            cacheWindow.reserve(static_cast<std::size_t>((lastCacheRow - firstCacheRow + 1) * columns));

            const auto appendRows = [&](int firstRow, int lastRow)
                {
                    for (int row = firstRow; row <= lastRow; ++row)
                    {
                        for (int column = 0; column < columns; ++column)
                        {
                            const std::size_t index = static_cast<std::size_t>(row * columns + column);

                            if (index >= entries.size())
                                break;

                            cacheWindow.emplace_back(entries[index]);
                        }
                    }
                };

            // Load visible cards first, then the two-row overscan above and below.
            appendRows(firstVisibleRow, lastVisibleRow);

            if (firstCacheRow < firstVisibleRow)
                appendRows(firstCacheRow, firstVisibleRow - 1);

            if (lastVisibleRow < lastCacheRow)
                appendRows(lastVisibleRow + 1, lastCacheRow);

            SkinImages::UpdateStickerCache(cacheWindow);

            const float baseX = ImGui::GetCursorPosX();
            const float baseY = ImGui::GetCursorPosY();

            for (int row = firstVisibleRow; row <= lastVisibleRow; ++row)
            {
                for (int column = 0; column < columns; ++column)
                {
                    const std::size_t index = static_cast<std::size_t>(row * columns + column);

                    if (index >= entries.size())
                        break;

                    const StickerKitInfo* sticker = entries[index];

                    if (!sticker)
                        continue;

                    ImGui::SetCursorPos(ImVec2(
                        baseX + static_cast<float>(column) * (cardWidth + spacingX),
                        baseY + static_cast<float>(row) * rowStride));

                    char id[48]{};
                    snprintf(id, sizeof(id), "Sticker_%d", sticker->id);

                    const std::string title = GetStickerDisplayName(*sticker);
                    const std::string subtitle = "ID " + std::to_string(sticker->id);
                    const SkinImages::Image* image = SkinImages::GetStickerImage(*sticker);

                    if (AssetCard(id, title, subtitle, selectedKit == sticker->id, cardWidth, image))
                    {
                        selectedKitOut = sticker->id;
                        changed = true;
                    }
                }
            }

            ImGui::SetCursorPos(ImVec2(baseX, baseY + static_cast<float>(rowCount) * rowStride));
            ImGui::Dummy(ImVec2(1.0f, 1.0f));
        }

        ImGui::EndChild();
        ImGui::PopStyleVar();
        return changed;
    }

    void RenderStickerBrowser(const ItemDefinitionInfo& item, Config::item_skin_t& skin)
    {
        g_stickerBrowser.slot = std::clamp(g_stickerBrowser.slot, 0, static_cast<int>(skin.stickers.size()) - 1);

        if (ImGui::Button("< Back to Weapon"))
        {
            CloseStickerBrowser();
            return;
        }

        ImGui::SameLine();

        if (g_FontContentBold)
            ImGui::PushFont(g_FontContentBold);

        ImGui::Text("%s - Sticker Browser", GetItemDisplayName(item).c_str());

        if (g_FontContentBold)
            ImGui::PopFont();

        ImGui::Spacing();
        ImGui::TextUnformatted("Sticker Slot");

        for (int i = 0; i < static_cast<int>(skin.stickers.size()); ++i)
        {
            if (i > 0)
                ImGui::SameLine();

            ImGui::PushID(i);

            char label[8]{};
            snprintf(label, sizeof(label), "%d", i + 1);

            if (ImGui::RadioButton(label, g_stickerBrowser.slot == i))
                g_stickerBrowser.slot = i;

            ImGui::PopID();
        }

        auto& sticker = skin.stickers[g_stickerBrowser.slot];

        ImGui::SameLine();

        if (ImGui::Button("Clear Sticker"))
        {
            const bool wasEffective = sticker.enabled && sticker.kit > 0;
            sticker.kit = 0;

            if (wasEffective)
            {
                skin.enabled = true;
                SkinChanger::ForceUpdate();
            }
        }

        const StickerKitInfo* current = Skins::g_ItemSchema.GetStickerKit(sticker.kit);

        if (current)
        {
            const std::string currentText =
                "Current: " + GetStickerDisplayName(*current) + " (ID " + std::to_string(current->id) + ")";
            RenderMutedWrappedText(currentText.c_str());
        }
        else if (sticker.kit > 0)
        {
            const std::string currentText = "Current ID: " + std::to_string(sticker.kit);
            RenderMutedWrappedText(currentText.c_str());
        }

        ImGui::Spacing();

        const std::string previousSearch = g_stickerBrowser.search;
        RenderSearchBox("StickerBrowserSearch", g_stickerBrowser.search, "Search stickers by name or ID...");

        if (previousSearch != g_stickerBrowser.search)
        {
            g_stickerBrowser.filterInitialized = false;
            g_stickerBrowser.resetScroll = true;
        }

        RefreshStickerFilter();

        if (Skins::g_ItemSchema.GetStickerKits().empty())
        {
            SkinImages::ClearStickerCache();
            ImGui::Spacing();
            RenderMutedWrappedText("The sticker catalogue could not be loaded from scripts/items/items_game.txt. "
                "Sticker Kit ID entry remains available in the weapon settings.");
            return;
        }

        ImGui::Spacing();
        ImGui::TextDisabled("%zu stickers - A-Z", g_stickerBrowser.filtered.size());
        ImGui::Spacing();

        int selectedKit = sticker.kit;

        if (RenderVirtualStickerGrid(g_stickerBrowser.filtered, sticker.kit, selectedKit))
        {
            sticker.kit = selectedKit;
            sticker.enabled = true;
            skin.enabled = true;
            SkinChanger::ForceUpdate();
        }
    }

    bool RenderStickerSettings(const ItemDefinitionInfo& item, Config::item_skin_t& skin)
    {
        static std::uint16_t lastDefinitionIndex = 0;
        static int selectedSlot = 0;

        if (lastDefinitionIndex != item.definitionIndex)
        {
            lastDefinitionIndex = item.definitionIndex;
            selectedSlot = 0;
        }

        selectedSlot = std::clamp(selectedSlot, 0, static_cast<int>(skin.stickers.size()) - 1);
        bool changed = false;

        if (MenuUI::BeginCard("##Stickers", "Stickers"))
        {
            RenderMutedWrappedText("Use Offset X / Offset Y for precise sticker placement.");
            ImGui::Spacing();

            ImGui::TextUnformatted("Sticker Slot");

            for (int i = 0; i < static_cast<int>(skin.stickers.size()); ++i)
            {
                if (i > 0)
                    ImGui::SameLine();

                ImGui::PushID(i);

                char label[8]{};
                snprintf(label, sizeof(label), "%d", i + 1);

                if (ImGui::RadioButton(label, selectedSlot == i))
                    selectedSlot = i;

                ImGui::PopID();
            }

            ImGui::Spacing();

            auto& sticker = skin.stickers[selectedSlot];
            ImGui::PushID(selectedSlot);

            const bool stickerWasEffective = sticker.enabled && sticker.kit > 0;
            const bool toggleChanged = MenuUI::ToggleRow("Enabled", "Enabled", &sticker.enabled);
            const bool stickerIsEffective = sticker.enabled && sticker.kit > 0;

            if (toggleChanged && stickerWasEffective != stickerIsEffective)
                changed = true;

            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted("Sticker Kit ID");
            ImGui::SameLine();

            constexpr float inputWidth = 120.0f;
            ImGui::SetCursorPosX(MenuUI::RightAlignedControlX(inputWidth));
            ImGui::SetNextItemWidth(inputWidth);

            const bool kitEdited = ImGui::InputInt("##StickerKit", &sticker.kit);
            const bool kitCommitted = ImGui::IsItemDeactivatedAfterEdit();

            if (kitEdited)
                sticker.kit = (std::max)(0, sticker.kit);

            if (kitCommitted && sticker.enabled)
                changed = true;

            if (const StickerKitInfo* stickerInfo = Skins::g_ItemSchema.GetStickerKit(sticker.kit))
                RenderMutedWrappedText(GetStickerDisplayName(*stickerInfo).c_str());
            else if (sticker.kit > 0)
                RenderMutedWrappedText("Unknown sticker ID. It will still be applied directly if the game accepts it.");

            if (ImGui::Button("Browse Stickers...", ImVec2(ImGui::GetContentRegionAvail().x, 0.0f)))
                OpenStickerBrowser(item.definitionIndex, selectedSlot);

            ImGui::BeginDisabled(!sticker.enabled || sticker.kit <= 0);

            const bool stickerEffectiveNow = sticker.enabled && sticker.kit > 0;

            MenuUI::SliderFloat("StickerWear", "Wear", &sticker.wear, 0.0f, 1.0f, "%.3f");
            if (ImGui::IsItemDeactivatedAfterEdit() && stickerEffectiveNow)
                changed = true;

            MenuUI::SliderFloat("StickerRotation", "Rotation", &sticker.rotation, -180.0f, 180.0f, "%.0f deg");
            if (ImGui::IsItemDeactivatedAfterEdit() && stickerEffectiveNow)
                changed = true;

            MenuUI::SliderFloat("StickerOffsetX", "Offset X", &sticker.offsetX, StickerPlacement::MIN_OFFSET, StickerPlacement::MAX_OFFSET, "%.3f");
            if (ImGui::IsItemDeactivatedAfterEdit() && stickerEffectiveNow)
                changed = true;

            MenuUI::SliderFloat("StickerOffsetY", "Offset Y", &sticker.offsetY, StickerPlacement::MIN_OFFSET, StickerPlacement::MAX_OFFSET, "%.3f");
            if (ImGui::IsItemDeactivatedAfterEdit() && stickerEffectiveNow)
                changed = true;

            if (ImGui::Button("Reset Position"))
            {
                if (sticker.offsetX != 0.0f || sticker.offsetY != 0.0f)
                {
                    sticker.offsetX = 0.0f;
                    sticker.offsetY = 0.0f;

                    if (stickerEffectiveNow)
                        changed = true;
                }
            }

            ImGui::EndDisabled();
            ImGui::PopID();
        }

        MenuUI::EndCard();
        return changed;
    }

    bool RenderAttachmentSettings(Config::item_skin_t& skin)
    {
        bool changed = false;
        auto& keychain = skin.keychain;

        if (MenuUI::BeginCard("##Attachments", "Charm"))
        {
            const bool keychainWasEffective = keychain.enabled && keychain.id > 0;
            const bool keychainToggleChanged = MenuUI::ToggleRow("KeychainEnabled", "Enabled", &keychain.enabled);
            const bool keychainIsEffective = keychain.enabled && keychain.id > 0;

            // Match sticker semantics: ID 0 is an empty charm slot and should not
            // trigger either the live weapon or the native preview item.
            if (keychainToggleChanged && keychainWasEffective != keychainIsEffective)
                changed = true;

            ImGui::BeginDisabled(!keychain.enabled);

            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted("Charm ID");
            ImGui::SameLine();

            constexpr float inputWidth = 120.0f;

            ImGui::SetCursorPosX(MenuUI::RightAlignedControlX(inputWidth));
            ImGui::SetNextItemWidth(inputWidth);

            const bool keychainIdEdited = ImGui::InputInt("##KeychainID", &keychain.id);
            const bool keychainIdCommitted = ImGui::IsItemDeactivatedAfterEdit();

            if (keychainIdEdited)
                keychain.id = (std::max)(0, keychain.id);

            if (keychainIdCommitted && keychain.enabled)
                changed = true;

            if (keychain.enabled && keychain.id <= 0)
                ImGui::TextDisabled("Select a charm ID above 0 to apply this slot.");

            const bool keychainEffectiveNow = keychain.enabled && keychain.id > 0;

            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted("Pattern Seed");
            ImGui::SameLine();

            ImGui::SetCursorPosX(MenuUI::RightAlignedControlX(inputWidth));
            ImGui::SetNextItemWidth(inputWidth);

            const bool keychainSeedEdited = ImGui::InputInt("##KeychainSeed", &keychain.seed);
            const bool keychainSeedCommitted = ImGui::IsItemDeactivatedAfterEdit();

            if (keychainSeedEdited)
                keychain.seed = std::clamp(keychain.seed, 0, 100000);

            if (keychainSeedCommitted && keychainEffectiveNow)
                changed = true;

            MenuUI::SliderFloat("KeychainOffsetX", "Offset X", &keychain.offsetX, -20.0f, 20.0f, "%.3f");
            if (ImGui::IsItemDeactivatedAfterEdit() && keychainEffectiveNow)
                changed = true;

            MenuUI::SliderFloat("KeychainOffsetY", "Offset Y", &keychain.offsetY, -20.0f, 20.0f, "%.3f");
            if (ImGui::IsItemDeactivatedAfterEdit() && keychainEffectiveNow)
                changed = true;

            MenuUI::SliderFloat("KeychainOffsetZ", "Offset Z", &keychain.offsetZ, -20.0f, 20.0f, "%.3f");
            if (ImGui::IsItemDeactivatedAfterEdit() && keychainEffectiveNow)
                changed = true;

            ImGui::BeginDisabled(true);
            ImGui::EndDisabled();

            RenderMutedWrappedText("Highlight is disabled until its native uint32 representation is verified.");

            ImGui::EndDisabled();
        }

        MenuUI::EndCard();
        return changed;
    }

    void RenderSkinGrid(std::uint16_t definitionIndex, Config::item_skin_t& skin, std::string& skinSearch, bool gloveUpdate = false)
    {
        const std::vector<PaintKitInfo>* paintKits = Skins::g_ItemSchema.GetPaintKitsForItem(definitionIndex);

        if (!paintKits)
        {
            ImGui::TextDisabled("No compatible skins found.");
            return;
        }

        const ItemDefinitionInfo* itemInfo = Skins::g_ItemSchema.GetItem(definitionIndex);

        std::vector<const PaintKitInfo*> filtered;
        filtered.reserve(paintKits->size());

        for (const auto& paintKit : *paintKits)
        {
            const std::string displayName = GetPaintKitDisplayName(paintKit);

            if (!MatchesSearch(skinSearch, displayName) && !MatchesSearch(skinSearch, paintKit.name) && !MatchesSearch(skinSearch, paintKit.descriptionTag))
                continue;

            filtered.emplace_back(&paintKit);
        }

        std::sort(filtered.begin(), filtered.end(), [](const PaintKitInfo* lhs, const PaintKitInfo* rhs)
            {
                if (!lhs || !rhs)
                    return lhs != nullptr;

                if (lhs->id == 0)
                    return rhs->id != 0;

                if (rhs->id == 0)
                    return false;

                return DisplayNameLess(GetPaintKitDisplayName(*lhs), GetPaintKitDisplayName(*rhs));
            });

        if (filtered.empty())
        {
            ImGui::TextDisabled("No skins match the search.");
            return;
        }

        RenderAssetGrid("##SkinGrid", filtered, [&](const PaintKitInfo* paintKit, float cardWidth)
            {
                const std::string displayName = GetPaintKitDisplayName(*paintKit);
                const bool selected = skin.paintKit == paintKit->id;

                char id[64]{};
                snprintf(id, sizeof(id), "Skin_%d", paintKit->id);

                std::string subtitle;

                if (paintKit->id != 0)
                    subtitle = "ID " + std::to_string(paintKit->id);

                const SkinImages::Image* image = itemInfo ? SkinImages::GetPaintKitImage(*itemInfo, *paintKit) : nullptr;

                if (AssetCard(id, displayName, subtitle, selected, cardWidth, image, SKIN_PREVIEW_SCALE))
                {
                    bool changed = false;

                    if (skin.paintKit != paintKit->id)
                    {
                        skin.paintKit = paintKit->id;
                        changed = true;
                    }

                    if (!skin.enabled)
                    {
                        skin.enabled = true;
                        changed = true;
                    }

                    if (changed)
                    {
                        if (gloveUpdate)
                            GloveChanger::ForceUpdate();
                        else
                            SkinChanger::ForceUpdate();
                    }
                }
            });
    }

    void RenderWeaponCard(const ItemDefinitionInfo* item, std::uint16_t& selectedWeapon, float cardWidth)
    {
        if (!item)
            return;

        const std::string displayName = GetItemDisplayName(*item);

        char id[64]{};
        snprintf(id, sizeof(id), "Weapon_%u", static_cast<unsigned int>(item->definitionIndex));

        const auto configIt = cfg.weapons.find(item->definitionIndex);
        const bool configured =
            configIt != cfg.weapons.end() &&
            configIt->second.enabled &&
            configIt->second.paintKit > 0;

        const SkinImages::Image* image = SkinImages::GetModelPreview(*item);

        if (AssetCard(id, displayName, configured ? "Configured" : "", selectedWeapon == item->definitionIndex, cardWidth, image))
            selectedWeapon = item->definitionIndex;
    }

    void RenderCurrentInventory(std::uint16_t& selectedWeapon, const std::string& search)
    {
        const std::vector<std::uint16_t> ownedWeapons = SkinChanger::GetOwnedWeaponDefinitionIndices();

        std::vector<const ItemDefinitionInfo*> entries;
        entries.reserve(ownedWeapons.size());

        for (const std::uint16_t definitionIndex : ownedWeapons)
        {
            const ItemDefinitionInfo* item = Skins::g_ItemSchema.GetItem(definitionIndex);

            if (!item || !item->isWeapon)
                continue;

            // Фильтр по команде: в текущем инвентаре показываем только оружие выбранной стороны
            if (!IsWeaponAllowedForTeam(definitionIndex, g_editTeam))
                continue;

            const std::string displayName = GetItemDisplayName(*item);

            if (!MatchesSearch(search, displayName) && !MatchesSearch(search, item->itemName))
                continue;

            entries.emplace_back(item);
        }

        std::sort(entries.begin(), entries.end(), [](const ItemDefinitionInfo* lhs, const ItemDefinitionInfo* rhs)
            {
                if (!lhs || !rhs)
                    return lhs != nullptr;

                return DisplayNameLess(GetItemDisplayName(*lhs), GetItemDisplayName(*rhs));
            });

        if (entries.empty())
            return;

        if (g_FontContentBold)
            ImGui::PushFont(g_FontContentBold);

        ImGui::TextUnformatted("Current Inventory");

        if (g_FontContentBold)
            ImGui::PopFont();

        ImGui::Separator();

        RenderAssetGrid("##CurrentInventoryGrid", entries, [&](const ItemDefinitionInfo* item, float cardWidth)
            {
                RenderWeaponCard(item, selectedWeapon, cardWidth);
            });

        ImGui::Spacing();
        ImGui::Spacing();
    }

    void RenderGunBrowser(std::uint16_t& selectedWeapon)
    {
        static std::string search;

        RenderSearchBox("GunSearch", search, "Search weapons...");
        ImGui::Spacing();

        RenderCurrentInventory(selectedWeapon, search);

        const auto& items = Skins::g_ItemSchema.GetItems();

        for (const auto& categoryInfo : kWeaponCategories)
        {
            std::vector<const ItemDefinitionInfo*> categoryItems;

            for (const auto& item : items)
            {
                if (!item.isWeapon || GetWeaponCategory(item) != categoryInfo.category)
                    continue;

                // Фильтр по команде: T видит только T-оружие, CT — только CT-оружие
                if (!IsWeaponAllowedForTeam(item.definitionIndex, g_editTeam))
                    continue;

                const std::string displayName = GetItemDisplayName(item);

                if (!MatchesSearch(search, displayName) && !MatchesSearch(search, item.itemName))
                    continue;

                categoryItems.emplace_back(&item);
            }

            if (categoryItems.empty())
                continue;

            std::sort(categoryItems.begin(), categoryItems.end(), [](const ItemDefinitionInfo* lhs, const ItemDefinitionInfo* rhs)
                {
                    if (!lhs || !rhs)
                        return lhs != nullptr;

                    return DisplayNameLess(GetItemDisplayName(*lhs), GetItemDisplayName(*rhs));
                });

            if (g_FontContentBold)
                ImGui::PushFont(g_FontContentBold);

            ImGui::TextUnformatted(categoryInfo.name);

            if (g_FontContentBold)
                ImGui::PopFont();

            ImGui::Separator();

            RenderAssetGrid(categoryInfo.name, categoryItems, [&](const ItemDefinitionInfo* item, float cardWidth)
                {
                    RenderWeaponCard(item, selectedWeapon, cardWidth);
                });

            ImGui::Spacing();
            ImGui::Spacing();
        }
    }

    void RenderGunDetails(std::uint16_t& selectedWeapon)
    {
        const ItemDefinitionInfo* selectedItem = Skins::g_ItemSchema.GetItem(selectedWeapon);

        if (!selectedItem)
        {
            selectedWeapon = 0;
            CloseStickerBrowser();
            return;
        }

        auto& skin = cfg.weapons[selectedWeapon];

        if (g_stickerBrowser.open)
        {
            if (g_stickerBrowser.weaponDefinition == selectedWeapon)
            {
                RenderStickerBrowser(*selectedItem, skin);
                return;
            }

            CloseStickerBrowser();
        }

        if (ImGui::Button("< Back to Weapons"))
        {
            selectedWeapon = 0;
            CloseStickerBrowser();
            return;
        }

        ImGui::SameLine();

        if (g_FontContentBold)
            ImGui::PushFont(g_FontContentBold);

        ImGui::TextUnformatted(GetItemDisplayName(*selectedItem).c_str());

        if (g_FontContentBold)
            ImGui::PopFont();

        ImGui::Spacing();

        static std::string skinSearch;

        // The upper skin/settings/preview section always consumes the remainder of the
        // visible skinchanger viewport. Stickers and charms live below it in the parent
        // window, so reaching them scrolls the parent instead of shrinking this section.
        const float topHeight = (std::max)(1.0f, ImGui::GetWindowHeight() - ImGui::GetCursorPosY() - ImGui::GetStyle().WindowPadding.y);

        const ModelPreview::Request previewRequest = ModelPreview::MakeWeaponRequest(selectedItem->definitionIndex, skin);

        MenuUI::BeginTwoColumnGrid("##GunTopSplit");

        if (MenuUI::BeginSizedCard("##GunSkinBrowser", "Skins", ImVec2(0.0f, topHeight),
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoNavFocus))
        {
            RenderSearchBox("GunSkinSearch", skinSearch, "Search skins...");
            ImGui::Spacing();

            const float gridHeight = (std::max)(1.0f, ImGui::GetContentRegionAvail().y);

            if (ImGui::BeginChild("##GunSkinGridScroll", ImVec2(0.0f, gridHeight), ImGuiChildFlags_None, ImGuiWindowFlags_NoNavFocus))
                RenderSkinGrid(selectedWeapon, skin, skinSearch);

            ImGui::EndChild();
        }

        MenuUI::EndSizedCard();
        MenuUI::NextGridColumn();

        ImGui::BeginChild("##GunRightTopPane", ImVec2(0.0f, topHeight), ImGuiChildFlags_None,
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoNavFocus);

        if (RenderItemSettings("##GunItemSettings", skin))
            SkinChanger::ForceUpdate();

        const float previewHeight = (std::max)(1.0f, ImGui::GetContentRegionAvail().y);

        if (MenuUI::BeginSizedCard("##GunPreviewCard", "Preview", ImVec2(0.0f, previewHeight),
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoNavFocus))
            ModelPreviewWidget::Render(previewRequest, 0.0f, ImGui::GetContentRegionAvail().y);

        MenuUI::EndSizedCard();
        ImGui::EndChild();
        MenuUI::EndTwoColumnGrid();

        ImGui::Spacing();

        // These cards deliberately have no fixed height child around them. They render at
        // their full natural height and extend the parent skinchanger page below the fold.
        MenuUI::BeginTwoColumnGrid("##GunCosmeticsSplit");

        if (RenderStickerSettings(*selectedItem, skin))
        {
            skin.enabled = true;
            SkinChanger::ForceUpdate();
        }

        MenuUI::NextGridColumn();

        if (RenderAttachmentSettings(skin))
        {
            skin.enabled = true;
            SkinChanger::ForceUpdate();
        }

        MenuUI::EndTwoColumnGrid();

        // Submit after every cosmetic control has produced its final state for this frame.
        ModelPreviewWidget::UpdateRequest(ModelPreview::MakeWeaponRequest(selectedItem->definitionIndex, skin));
    }

    void RenderGuns()
    {
        static std::uint16_t selectedWeapon = 0;

        // Если переключили команду и выбранное оружие недоступно новой команде — сбрасываем выбор
        if (selectedWeapon != 0 && !IsWeaponAllowedForTeam(selectedWeapon, g_editTeam))
        {
            selectedWeapon = 0;
            CloseStickerBrowser();
        }

        if (selectedWeapon == 0)
            RenderGunBrowser(selectedWeapon);
        else
            RenderGunDetails(selectedWeapon);
    }

    template <typename FilterFn>
    void RenderModelBrowser(
        const char* searchId,
        const char* searchHint,
        const char* gridId,
        std::string& search,
        std::uint16_t& selectedDefinition,
        FilterFn filterFn)
    {
        RenderSearchBox(searchId, search, searchHint);
        ImGui::Spacing();

        std::vector<const ItemDefinitionInfo*> entries;

        for (const auto& item : Skins::g_ItemSchema.GetItems())
        {
            if (!filterFn(item))
                continue;

            const std::string displayName = GetItemDisplayName(item);

            if (!MatchesSearch(search, displayName) && !MatchesSearch(search, item.itemName))
                continue;

            entries.emplace_back(&item);
        }

        std::sort(entries.begin(), entries.end(), [](const ItemDefinitionInfo* lhs, const ItemDefinitionInfo* rhs)
            {
                if (!lhs || !rhs)
                    return lhs != nullptr;

                return DisplayNameLess(GetItemDisplayName(*lhs), GetItemDisplayName(*rhs));
            });

        RenderAssetGrid(gridId, entries, [&](const ItemDefinitionInfo* item, float cardWidth)
            {
                const std::string displayName = GetItemDisplayName(*item);

                char id[64]{};
                snprintf(id, sizeof(id), "Model_%u", static_cast<unsigned int>(item->definitionIndex));

                const SkinImages::Image* image = SkinImages::GetModelPreview(*item);

                if (AssetCard(id, displayName, "", selectedDefinition == item->definitionIndex, cardWidth, image))
                    selectedDefinition = item->definitionIndex;
            });
    }

    void RenderKnifeDetails(std::uint16_t& selectedKnife)
    {
        const ItemDefinitionInfo* itemInfo = Skins::g_ItemSchema.GetItem(selectedKnife);

        if (!itemInfo)
        {
            selectedKnife = 0;
            return;
        }

        if (ImGui::Button("< Back to Knives"))
        {
            selectedKnife = 0;
            return;
        }

        ImGui::SameLine();

        if (g_FontContentBold)
            ImGui::PushFont(g_FontContentBold);

        ImGui::TextUnformatted(GetItemDisplayName(*itemInfo).c_str());

        if (g_FontContentBold)
            ImGui::PopFont();

        if (cfg.knifeDefinition != selectedKnife)
        {
            cfg.knifeDefinition = selectedKnife;
            SkinChanger::ForceUpdate();
        }

        auto& skin = cfg.knives[selectedKnife];

        static std::string skinSearch;

        ImGui::Spacing();
        RenderSearchBox("KnifeSkinSearch", skinSearch, "Search knife skins...");
        ImGui::Spacing();

        RenderSkinGrid(selectedKnife, skin, skinSearch);
        ImGui::Spacing();

        if (RenderItemSettings("##KnifeItemSettings", skin))
            SkinChanger::ForceUpdate();
    }

    void RenderKnives()
    {
        static std::uint16_t selectedKnife = 0;
        static std::string search;

        if (selectedKnife != 0)
        {
            RenderKnifeDetails(selectedKnife);
            return;
        }

        RenderModelBrowser(
            "KnifeSearch",
            "Search knives...",
            "##KnifeGrid",
            search,
            selectedKnife,
            [](const ItemDefinitionInfo& item)
            {
                return item.isKnife && item.definitionIndex >= 500;
            });
    }

    void RenderGloveDetails(std::uint16_t& selectedGlove)
    {
        const ItemDefinitionInfo* itemInfo = Skins::g_ItemSchema.GetItem(selectedGlove);

        if (!itemInfo)
        {
            selectedGlove = 0;
            return;
        }

        if (ImGui::Button("< Back to Gloves"))
        {
            selectedGlove = 0;
            return;
        }

        ImGui::SameLine();

        if (g_FontContentBold)
            ImGui::PushFont(g_FontContentBold);

        ImGui::TextUnformatted(GetItemDisplayName(*itemInfo).c_str());

        if (g_FontContentBold)
            ImGui::PopFont();

        if (cfg.gloveDefinition != selectedGlove)
        {
            cfg.gloveDefinition = selectedGlove;
            GloveChanger::ForceUpdate();
        }

        auto& skin = cfg.gloves[selectedGlove];

        static std::string skinSearch;

        ImGui::Spacing();
        RenderSearchBox("GloveSkinSearch", skinSearch, "Search glove finishes...");
        ImGui::Spacing();

        RenderSkinGrid(selectedGlove, skin, skinSearch, true);
        ImGui::Spacing();

        if (RenderItemSettings("##GloveItemSettings", skin, false, false))
            GloveChanger::ForceUpdate();
    }

    void RenderGloves()
    {
        static std::uint16_t selectedGlove = 0;
        static std::string search;

        if (selectedGlove != 0)
        {
            RenderGloveDetails(selectedGlove);
            return;
        }

        RenderModelBrowser(
            "GloveSearch",
            "Search gloves...",
            "##GloveGrid",
            search,
            selectedGlove,
            [](const ItemDefinitionInfo& item)
            {
                return item.isGlove && item.definitionIndex != 5028 && item.definitionIndex != 5029;
            });
    }

    void RenderAgents()
    {
        static int selectedTeam = 0;
        static std::string terroristSearch;
        static std::string counterTerroristSearch;

        static constexpr const char* teamTabs[] = { "Terrorists", "Counter-Terrorists" };

        RenderSubTabSelector("##AgentTeamSelector", teamTabs, selectedTeam);
        ImGui::Spacing();

        std::uint16_t& selectedDefinition = cfg.agentDefinition;
        std::string& search = selectedTeam == 0 ? terroristSearch : counterTerroristSearch;

        if (ImGui::Button("Use Default Agent") && selectedDefinition != 0)
        {
            selectedDefinition = 0;
            AgentVoice::Reset();
            SkinChanger::ForceAgentUpdate();
        }

        if (selectedDefinition != 0)
        {
            const ItemDefinitionInfo* selected = Skins::g_ItemSchema.GetItem(selectedDefinition);

            if (!selected || !selected->isAgent || !selected->hasUsableAgentModel || SkinChanger::IsAgentDefinitionRejected(selectedDefinition))
            {
                selectedDefinition = 0;
                AgentVoice::Reset();
                SkinChanger::ForceAgentUpdate();
            }
            else
            {
                ImGui::SameLine();
                ImGui::TextDisabled("Selected: %s", GetItemDisplayName(*selected).c_str());
            }
        }

        ImGui::Spacing();
        RenderSearchBox(selectedTeam == 0 ? "TAgentSearch" : "CTAgentSearch", search, "Search agents...");
        ImGui::Spacing();

        std::vector<const ItemDefinitionInfo*> entries;

        for (const auto& item : Skins::g_ItemSchema.GetItems())
        {
            if (!item.isAgent || !item.hasUsableAgentModel || SkinChanger::IsAgentDefinitionRejected(item.definitionIndex))
                continue;

            if (selectedTeam == 0 && !item.isTerroristAgent)
                continue;

            if (selectedTeam == 1 && !item.isCounterTerroristAgent)
                continue;

            const std::string displayName = GetItemDisplayName(item);

            if (!MatchesSearch(search, displayName) && !MatchesSearch(search, item.itemName))
                continue;

            entries.emplace_back(&item);
        }

        std::sort(entries.begin(), entries.end(), [](const ItemDefinitionInfo* lhs, const ItemDefinitionInfo* rhs)
            {
                if (!lhs || !rhs)
                    return lhs != nullptr;

                return DisplayNameLess(GetItemDisplayName(*lhs), GetItemDisplayName(*rhs));
            });

        const float splitHeight = (std::max)(280.0f, ImGui::GetContentRegionAvail().y);

        ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(5.0f, 0.0f));

        if (ImGui::BeginTable("##AgentPreviewSplit", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoSavedSettings))
        {
            ImGui::TableSetupColumn("##AgentCardsColumn", ImGuiTableColumnFlags_WidthStretch, 4.0f);
            ImGui::TableSetupColumn("##AgentPreviewColumn", ImGuiTableColumnFlags_WidthStretch, 1.0f);
            ImGui::TableNextRow();

            ImGui::TableSetColumnIndex(0);

            if (MenuUI::BeginSizedCard("##AgentBrowserPane", "Agents", ImVec2(0.0f, splitHeight), ImGuiWindowFlags_NoNavFocus))
            {
                RenderAssetGrid("##AgentGrid", entries, [&](const ItemDefinitionInfo* item, float cardWidth)
                    {
                        if (!item)
                            return;

                        const std::string displayName = GetItemDisplayName(*item);

                        char id[64]{};
                        snprintf(id, sizeof(id), "Agent_%u", static_cast<unsigned int>(item->definitionIndex));

                        const SkinImages::Image* image = SkinImages::GetModelPreview(*item);
                        const bool selected = selectedDefinition == item->definitionIndex;

                        if (AssetCard(id, displayName, selected ? "Selected" : "", selected, cardWidth, image))
                        {
                            selectedDefinition = item->definitionIndex;

                            // --- СБРОС СОСТОЯНИЯ ПЕРЕД ПРИМЕНЕНИЕМ НОВОГО АГЕНТА ---
                            AgentVoice::Reset();
                            SkinChanger::ForceAgentUpdate();
                        }
                    });
            }

            MenuUI::EndSizedCard();
            ImGui::TableSetColumnIndex(1);

            if (MenuUI::BeginSizedCard("##AgentPreviewPane", "Preview", ImVec2(0.0f, splitHeight),
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoNavFocus))
            {
                const ItemDefinitionInfo* previewAgent = selectedDefinition != 0 ? Skins::g_ItemSchema.GetItem(selectedDefinition) : nullptr;

                if (previewAgent && previewAgent->isAgent && previewAgent->hasUsableAgentModel && !SkinChanger::IsAgentDefinitionRejected(previewAgent->definitionIndex))
                {
                    const ModelPreview::Request request = ModelPreview::MakeAgentRequest(previewAgent->definitionIndex);
                    ModelPreviewWidget::UpdateRequest(request);
                    ModelPreviewWidget::Render(request, 0.0f, ImGui::GetContentRegionAvail().y);
                }
                else
                {
                    const char* message = "Select an agent to preview.";
                    const ImVec2 textSize = ImGui::CalcTextSize(message);
                    const ImVec2 available = ImGui::GetContentRegionAvail();

                    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (std::max)(0.0f, (available.x - textSize.x) * 0.5f));
                    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (std::max)(0.0f, (available.y - textSize.y) * 0.5f));
                    ImGui::TextDisabled("%s", message);
                }
            }

            MenuUI::EndSizedCard();
            ImGui::EndTable();
        }

        ImGui::PopStyleVar();
    }

    void RenderMusicKits()
    {
        static std::string search;
        static std::string appliedSearch;
        static std::vector<const MusicKitInfo*> entries;
        static bool initialized = false;

        auto& selectedId = cfg.musicKitId;
        const auto& kits = Skins::g_ItemSchema.GetMusicKits();

        if (selectedId && !Skins::g_ItemSchema.GetMusicKit(selectedId))
        {
            selectedId = 0;
            MusicKitChanger::PublishSettings();
        }

        RenderSearchBox("MusicKitSearch", search, "Search music kits...");
        ImGui::Spacing();

        if (kits.empty())
            ImGui::TextDisabled("Failed to load music kits.");

        if (!initialized || search != appliedSearch)
        {
            initialized = true;
            appliedSearch = search;

            std::string query = search;
            std::transform(query.begin(), query.end(), query.begin(), [](unsigned char c)
                {
                    return static_cast<char>(std::tolower(c));
                });

            entries.clear();
            entries.emplace_back(nullptr);

            for (const auto& kit : kits)
            {
                if (query.empty() || kit.searchText.find(query) != std::string::npos)
                    entries.emplace_back(&kit);
            }

            std::sort(entries.begin() + 1, entries.end(), [](const MusicKitInfo* a, const MusicKitInfo* b)
                {
                    return DisplayNameLess(a->displayName, b->displayName);
                });
        }

        if (MenuUI::BeginSizedCard("##MusicKitBrowser", "Music Kits", ImVec2(0.0f, (std::max)(280.0f, ImGui::GetContentRegionAvail().y)), ImGuiWindowFlags_NoNavFocus))
        {
            RenderAssetGrid("##MusicKitGrid", entries, [&](const MusicKitInfo* kit, float cardWidth)
                {
                    const int id = kit ? kit->id : 0;
                    char widgetId[48]{};
                    snprintf(widgetId, sizeof(widgetId), "MusicKit_%d", id);

                    const bool selected = selectedId == id;
                    const std::string title = kit ? kit->displayName : "Default";
                    const char* subtitle = kit ? "" : "Use equipped music";

                    if (selected)
                        subtitle = "Selected";

                    if (AssetCard(widgetId, title, subtitle, selected, cardWidth, kit ? SkinImages::GetMusicKitImage(id) : nullptr))
                    {
                        selectedId = id;
                        MusicKitChanger::PublishSettings();
                    }
                });
        }

        MenuUI::EndSizedCard();
    }

}

void RenderSkinChangerMenu()
{
    static int selectedTab = 0;

    static constexpr const char* tabs[] =
    {
        "Guns",
        "Knives",
        "Gloves",
        "Agent",
        "Music Kits"
    };

    g_cfg = &Config::loadouts[g_editTeam & 1];

    RenderSubTabSelector("##SkinChangerModeSelector", tabs, selectedTab);

    if (selectedTab != 0 && g_stickerBrowser.open)
        CloseStickerBrowser();

    MenuUI::BeginCompactContent();

    if (MenuUI::BeginCard("##SkinChangerGeneral", "Skin Changer"))
    {
        ImGui::TextUnformatted("Edit loadout for:");
        ImGui::SameLine();
        ImGui::RadioButton("CT", &g_editTeam, Config::TEAM_CT);
        ImGui::SameLine();
        ImGui::RadioButton("T", &g_editTeam, Config::TEAM_T);

        g_cfg = &Config::loadouts[g_editTeam & 1];

        bool enabled = cfg.enabled;
        if (ImGui::Checkbox("Enable Skin Changer", &enabled))
            cfg.enabled = enabled;
    }
    MenuUI::EndCard();

    ImGui::BeginDisabled(!cfg.enabled);

    switch (selectedTab)
    {
    case 0:
        RenderGuns();
        break;
    case 1:
        RenderKnives();
        break;
    case 2:
        RenderGloves();
        break;
    case 3:
        RenderAgents();
        break;
    case 4:
        RenderMusicKits();
        break;
    default:
        selectedTab = 0;
        break;
    }

    ImGui::EndDisabled();

    // Commit expensive live cosmetic updates after continuous UI edits finish.
    SkinChanger::SetInteractiveEditActive(ImGui::IsAnyItemActive());

    MenuUI::EndCompactContent();
}