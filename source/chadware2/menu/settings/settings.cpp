#include "settings.h"
#include "../../features/skinchanger/music_kit_changer.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <Windows.h>
#include <shellapi.h>

#include "../themes/editor.h"
#include "../../config/config.h"
#include "../../config/configmanager.h"
#include "../../features/skinchanger/skinchanger.h"
#include "../../features/skinchanger/glove_changer.h"

namespace
{
    using internal_config::ConfigManager;

    std::filesystem::path LastUsedConfigPath()
    {
        return ConfigManager::GetConfigDirectory() / "last_used_config.txt";
    }

    void SaveLastUsedConfigName(const std::string& name)
    {
        std::ofstream out(LastUsedConfigPath(), std::ios::trunc);
        if (out)
            out << name;
    }

    bool LoadLastUsedConfigName(std::string& name)
    {
        std::ifstream in(LastUsedConfigPath());
        if (!in)
            return false;

        std::getline(in, name);
        return !name.empty();
    }

    void RefreshConfigList(std::vector<std::string>& configs)
    {
        configs = ConfigManager::ListConfigs();
        std::sort(configs.begin(), configs.end());
    }

    void OpenConfigFolder()
    {
        const std::filesystem::path folder = ConfigManager::GetConfigDirectory();
        ShellExecuteW(nullptr, L"open", folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }

    void RefreshCosmetics()
    {
        MusicKitChanger::PublishSettings();
        SkinChanger::ForceUpdate();
        SkinChanger::ForceAgentUpdate();
        GloveChanger::ForceUpdate();
    }

    void ResetConfigToDefaults()
    {
        Config::loadouts[Config::TEAM_CT] = Config::skin_changer_t{};
        Config::loadouts[Config::TEAM_T] = Config::skin_changer_t{};
        Config::ui = Config::ui_t{};
        ApplyThemePresetByName("__DEFAULT__");
        RefreshCosmetics();
    }
}

void RenderSettingsEditor()
{
    static bool initialized = false;
    static char configName[128] = "Default";
    static int selected = -1;
    static std::vector<std::string> configs;
    static std::string activeConfig;

    if (!initialized)
    {
        RefreshConfigList(configs);

        std::string last;
        if (LoadLastUsedConfigName(last))
        {
            if (last == "__DEFAULT__")
            {
                selected = -2;
                activeConfig = "Default";
            }
            else
            {
                const auto it = std::find(configs.begin(), configs.end(), last);
                if (it != configs.end())
                {
                    selected = static_cast<int>(std::distance(configs.begin(), it));
                    activeConfig = last;
                }
            }
        }

        initialized = true;
    }

    MenuUI::BeginCompactContent();
    MenuUI::BeginTwoColumnGrid("##SettingsConfigGrid");

    if (MenuUI::BeginCard("##SaveConfigCard", "Save Config"))
    {
        if (ImGui::BeginTable("##SaveConfigRow", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoSavedSettings))
        {
            ImGui::TableSetupColumn("##Name", ImGuiTableColumnFlags_WidthStretch, 1.0f);
            ImGui::TableSetupColumn("##Save", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight());
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::SetNextItemWidth(-FLT_MIN);
            ImGui::InputTextWithHint("##config_name", "Config name", configName, IM_ARRAYSIZE(configName));
            ImGui::TableSetColumnIndex(1);

            const float iconSize = ImGui::GetFrameHeight();
            if (IconButton("save_config", ICON_SAVE, ImVec2(iconSize, iconSize)) && configName[0] != '\0' && ConfigManager::Save(configName))
            {
                activeConfig = configName;
                SaveLastUsedConfigName(activeConfig);
                RefreshConfigList(configs);
                const auto it = std::find(configs.begin(), configs.end(), activeConfig);
                selected = it != configs.end() ? static_cast<int>(std::distance(configs.begin(), it)) : -1;
            }

            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Save config");

            ImGui::EndTable();
        }
    }
    MenuUI::EndCard();

    if (MenuUI::BeginCard("##ManageConfigsCard", "Manage Configs"))
    {
        const char* current = selected == -2 ? "Default (Built-in)" : selected >= 0 && selected < static_cast<int>(configs.size()) ? configs[selected].c_str() : "Select config";
        ImGui::SetNextItemWidth(-FLT_MIN);

        if (ImGui::BeginCombo("##config_combo", current))
        {
            if (ImGui::Selectable("Default (Built-in)", selected == -2))
                selected = -2;

            if (!configs.empty())
                ImGui::Separator();

            for (int i = 0; i < static_cast<int>(configs.size()); ++i)
            {
                if (ImGui::Selectable(configs[i].c_str(), selected == i))
                    selected = i;
            }
            ImGui::EndCombo();
        }

        const float iconSize = ImGui::GetFrameHeight();
        if (IconButton("refresh_configs", ICON_RELOAD_SPINNER, ImVec2(iconSize, iconSize)))
            RefreshConfigList(configs);

        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Refresh config list");

        ImGui::SameLine();

        if (IconButton("load_config", ICON_LOAD, ImVec2(iconSize, iconSize)))
        {
            if (selected == -2)
            {
                ResetConfigToDefaults();
                activeConfig = "Default";
                SaveLastUsedConfigName("__DEFAULT__");
            }
            else if (selected >= 0 && selected < static_cast<int>(configs.size()) && ConfigManager::Load(configs[selected]))
            {
                activeConfig = configs[selected];
                SaveLastUsedConfigName(activeConfig);
                if (!ApplyThemePresetByName(Config::ui.themePreset))
                    ApplyThemePresetByName("__DEFAULT__");
                RefreshCosmetics();
            }
        }

        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Load config");

        ImGui::SameLine();

        if (IconButton("delete_config", ICON_CANCEL_CROSS, ImVec2(iconSize, iconSize)) && selected >= 0 && selected < static_cast<int>(configs.size()))
        {
            const std::string name = configs[selected];
            if (ConfigManager::Delete(name))
            {
                if (activeConfig == name)
                    activeConfig.clear();
                RefreshConfigList(configs);
                selected = -1;
            }
        }
        ImGui::SameLine();

        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Delete config");

        if (IconButton("open_config_folder", ICON_FOLDER_OPEN, ImVec2(iconSize, iconSize)))
            OpenConfigFolder();

        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Open config folder");
    }

    MenuUI::EndCard();

    MenuUI::NextGridColumn();

    if (MenuUI::BeginCard("##CurrentConfigCard", "Current"))
    {
        ImGui::TextDisabled("Config");
        ImGui::SameLine();
        ImGui::TextUnformatted(activeConfig.empty() ? "None" : activeConfig.c_str());
        ImGui::TextDisabled("Theme");
        ImGui::SameLine();
        ImGui::TextUnformatted(Config::ui.themePreset == "__DEFAULT__" ? "Default" : Config::ui.themePreset.c_str());
    }
    MenuUI::EndCard();

    MenuUI::EndTwoColumnGrid();
    MenuUI::EndCompactContent();
}
