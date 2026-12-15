#pragma once

#include <string>
#include <vector>

#include "../menu.h"

struct ThemePreset
{
    float alpha = 0.80f;
    float aWin = 0.90f;
    float aChild = 0.86f;
    float aFrame = 0.84f;
    float aTitle = 0.92f;
    float aPopup = 0.90f;
    float aMenu = 0.92f;

    float rWin = 10.0f;
    float rChild = 10.0f;
    float rFrame = 10.0f;
    float rPopup = 8.0f;
    float rScroll = 10.0f;
    float rGrab = 10.0f;
    float rTab = 10.0f;

    ImVec2 framePadding = ImVec2(10.0f, 8.0f);
    ImVec4 colors[ImGuiCol_COUNT]{};
    float fontScale = 1.0f;

    void FromCurrentStyle();
    void ApplyToImGui() const;
};

ThemePreset MakeDefaultPreset();

bool SavePresetToFile(const ThemePreset& T, const std::string& name);
bool LoadPresetFromFile(ThemePreset& T, const std::string& name);
void ListPresetFiles(std::vector<std::string>& outNames);
bool ApplyThemePresetByName(const std::string& name);

void RenderThemeEditor();
void DrawStyleEditor();
