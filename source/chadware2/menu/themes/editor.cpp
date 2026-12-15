#include <algorithm>
#include <filesystem>
#include <fstream>
#include <cstring>
#include <sstream>

#include "editor.h"
#include "../menu.h"
#include "../../config/config.h"

static std::string g_PendingThemePreset;
static bool g_HasPendingThemePreset = false;

void RenderThemeEditor()
{
    DrawStyleEditor();
}

void ThemePreset::FromCurrentStyle()
{
    ImGuiStyle& s = ImGui::GetStyle();
    alpha = s.Alpha;
    rWin = s.WindowRounding;
    rChild = s.ChildRounding;
    rFrame = s.FrameRounding;
    rPopup = s.PopupRounding;
    rScroll = s.ScrollbarRounding;
    rGrab = s.GrabRounding;
    rTab = s.TabRounding;

    aWin = s.Colors[ImGuiCol_WindowBg].w;
    aChild = s.Colors[ImGuiCol_ChildBg].w;
    aFrame = s.Colors[ImGuiCol_FrameBg].w;
    aTitle = s.Colors[ImGuiCol_TitleBg].w;
    aPopup = s.Colors[ImGuiCol_PopupBg].w;
    aMenu = s.Colors[ImGuiCol_MenuBarBg].w;

    framePadding = s.FramePadding;

    for (int i = 0; i < ImGuiCol_COUNT; ++i)
        colors[i] = s.Colors[i];

    fontScale = ImGui::GetIO().FontGlobalScale;
}

void ThemePreset::ApplyToImGui() const
{
    ImGuiStyle& s = ImGui::GetStyle();
    s.Alpha = alpha;

    s.WindowRounding = rWin;
    s.ChildRounding = rChild;
    s.FrameRounding = rFrame;
    s.PopupRounding = rPopup;
    s.ScrollbarRounding = rScroll;
    s.GrabRounding = rGrab;
    s.TabRounding = rTab;

    s.FramePadding = framePadding;

    for (int i = 0; i < ImGuiCol_COUNT; ++i)
        s.Colors[i] = colors[i];

    s.Colors[ImGuiCol_WindowBg].w = aWin;
    s.Colors[ImGuiCol_ChildBg].w = aChild;
    s.Colors[ImGuiCol_FrameBg].w = aFrame;
    s.Colors[ImGuiCol_TitleBg].w = aTitle;
    s.Colors[ImGuiCol_TitleBgActive].w = aTitle;
    s.Colors[ImGuiCol_TitleBgCollapsed].w = aTitle;
    s.Colors[ImGuiCol_PopupBg].w = aPopup;
    s.Colors[ImGuiCol_MenuBarBg].w = aMenu;

    ImGuiIO& io = ImGui::GetIO();
    io.FontGlobalScale = fontScale;
}

ThemePreset MakeDefaultPreset()
{
    ThemePreset t;

    // Alpha
    t.alpha = 0.80f;
    t.aWin = 0.90f;
    t.aChild = 0.86f;
    t.aFrame = 0.84f;
    t.aTitle = 0.92f;
    t.aPopup = 0.90f;
    t.aMenu = 0.92f;

    // Rounding
    t.rWin = 15.f;
    t.rChild = 10.f;
    t.rFrame = 7.5f;
    t.rPopup = 8.f;
    t.rScroll = 10.f;
    t.rGrab = 10.f;
    t.rTab = 10.f;

    t.framePadding = ImVec2(8.0f, 8.0f);

    auto rgba = [](float r, float g, float b, float a = 1.0f)
    {
        return ImVec4(r / 255.f, g / 255.f, b / 255.f, a);
    };

    ImVec4 WIN = rgba(18, 19, 23, 0.92f);
    ImVec4 CHILD = rgba(28, 29, 34, 0.88f);
    ImVec4 FRAME = rgba(44, 46, 54, 0.86f);
    ImVec4 HOV = rgba(58, 60, 68, 0.92f);
    ImVec4 TXT = rgba(235, 235, 245);
    ImVec4 TXTdim = rgba(160, 160, 175);
    ImVec4 ACC = rgba(236, 64, 122);
    ImVec4 ACC_H = rgba(255, 99, 155);
    ImVec4 ACC_A = rgba(214, 41, 118);
    ImVec4 BORDER = rgba(64, 67, 76, 1.0f);

    ImVec4* c = t.colors;
    for (int i = 0; i < ImGuiCol_COUNT; i++)
        c[i] = ImVec4(1, 1, 1, 1); // init

    c[ImGuiCol_WindowBg] = WIN;
    c[ImGuiCol_ChildBg] = CHILD;
    c[ImGuiCol_PopupBg] = CHILD;
    c[ImGuiCol_Text] = TXT;
    c[ImGuiCol_TextDisabled] = TXTdim;

    c[ImGuiCol_FrameBg] = FRAME;
    c[ImGuiCol_FrameBgHovered] = HOV;
    c[ImGuiCol_FrameBgActive] = ACC_A;

    c[ImGuiCol_TitleBg] = WIN;
    c[ImGuiCol_TitleBgActive] = WIN;
    c[ImGuiCol_TitleBgCollapsed] = WIN;
    c[ImGuiCol_MenuBarBg] = WIN;

    c[ImGuiCol_Border] = BORDER;
    c[ImGuiCol_BorderShadow] = rgba(0, 0, 0, 0.0f);

    c[ImGuiCol_CheckMark] = ACC;
    c[ImGuiCol_SliderGrab] = ACC;
    c[ImGuiCol_SliderGrabActive] = ACC_A;

    c[ImGuiCol_Button] = rgba(56, 58, 66);
    c[ImGuiCol_ButtonHovered] = ACC_H;
    c[ImGuiCol_ButtonActive] = ACC_A;

    c[ImGuiCol_Header] = rgba(50, 52, 60);
    c[ImGuiCol_HeaderHovered] = ACC_H;
    c[ImGuiCol_HeaderActive] = ACC_A;

    c[ImGuiCol_Separator] = BORDER;
    c[ImGuiCol_SeparatorHovered] = ACC_H;
    c[ImGuiCol_SeparatorActive] = ACC_A;

    c[ImGuiCol_ScrollbarBg] = WIN;
    c[ImGuiCol_ScrollbarBg].w = 0.6f;
    c[ImGuiCol_ScrollbarGrab] = rgba(74, 77, 88, 0.6f);
    c[ImGuiCol_ScrollbarGrabHovered] = rgba(92, 95, 108);
    c[ImGuiCol_ScrollbarGrabActive] = rgba(110, 114, 128);

    c[ImGuiCol_ResizeGrip] = rgba(90, 92, 102, 0.25f);
    c[ImGuiCol_ResizeGripHovered] = ACC_H;
    c[ImGuiCol_ResizeGripActive] = ACC_A;

    c[ImGuiCol_Tab] = rgba(52, 54, 62, 0.95f);
    c[ImGuiCol_TabHovered] = ACC_H;
    c[ImGuiCol_TabActive] = ACC;
    c[ImGuiCol_TabUnfocused] = rgba(52, 54, 62, 0.95f);
    c[ImGuiCol_TabUnfocusedActive] = rgba(70, 72, 82, 0.95f);

    c[ImGuiCol_TextSelectedBg] = rgba(60, 70, 120, 0.35f);
    c[ImGuiCol_NavHighlight] = ACC;
    c[ImGuiCol_NavWindowingHighlight] = rgba(255, 255, 255, 0.75f);
    c[ImGuiCol_NavWindowingDimBg] = rgba(0, 0, 0, 0.2f);
    c[ImGuiCol_ModalWindowDimBg] = rgba(0, 0, 0, 0.4f);

    return t;
}

// ----------------- Persistence -----------------
static std::filesystem::path PresetDir()
{
    auto p = std::filesystem::current_path() / "imgui_presets";
    std::error_code ec;
    std::filesystem::create_directories(p, ec);
    return p;
}

bool SavePresetToFile(const ThemePreset& T, const std::string& name)
{
    if (name.empty())
        return false;

    auto file = PresetDir() / (name + ".style");
    std::ofstream out(file);
    if (!out)
        return false;

    out << "alpha=" << T.alpha << "\n";
    out << "a_win=" << T.aWin << "\n";
    out << "a_child=" << T.aChild << "\n";
    out << "a_frame=" << T.aFrame << "\n";
    out << "a_title=" << T.aTitle << "\n";
    out << "a_popup=" << T.aPopup << "\n";
    out << "a_menu=" << T.aMenu << "\n";

    out << "r_win=" << T.rWin << "\n";
    out << "r_child=" << T.rChild << "\n";
    out << "r_frame=" << T.rFrame << "\n";
    out << "r_popup=" << T.rPopup << "\n";
    out << "r_scroll=" << T.rScroll << "\n";
    out << "r_grab=" << T.rGrab << "\n";
    out << "r_tab=" << T.rTab << "\n";

    out << "frame_padding_x=" << T.framePadding.x << "\n";
    out << "frame_padding_y=" << T.framePadding.y << "\n";

    for (int i = 0; i < ImGuiCol_COUNT; ++i)
    {
        const ImVec4& c = T.colors[i];
        out << "color[" << i << "]=" << c.x << "," << c.y << "," << c.z << "," << c.w << "\n";
    }

    out << "font_scale=" << T.fontScale << "\n";

    return true;
}

bool LoadPresetFromFile(ThemePreset& T, const std::string& name)
{
    auto file = PresetDir() / (name + ".style");
    std::ifstream in(file);
    if (!in)
        return false;

    T.FromCurrentStyle();

    std::string line, key, val;
    auto parseKV = [](const std::string& s, std::string& k, std::string& v)
    {
        auto p = s.find('=');
        if (p == std::string::npos)
            return false;

        k = s.substr(0, p);
        v = s.substr(p + 1);
        return true;
    };

    while (std::getline(in, line))
    {
        std::string k, v;
        if (!parseKV(line, k, v))
            continue;

        // float f; int idx;
        int idx;

        if (k == "alpha")
            T.alpha = std::stof(v);
        else if (k == "a_win")
            T.aWin = std::stof(v);
        else if (k == "a_child")
            T.aChild = std::stof(v);
        else if (k == "a_frame")
            T.aFrame = std::stof(v);
        else if (k == "a_title")
            T.aTitle = std::stof(v);
        else if (k == "a_popup")
            T.aPopup = std::stof(v);
        else if (k == "a_menu")
            T.aMenu = std::stof(v);

        else if (k == "r_win")
            T.rWin = std::stof(v);
        else if (k == "r_child")
            T.rChild = std::stof(v);
        else if (k == "r_frame")
            T.rFrame = std::stof(v);
        else if (k == "r_popup")
            T.rPopup = std::stof(v);
        else if (k == "r_scroll")
            T.rScroll = std::stof(v);
        else if (k == "r_grab")
            T.rGrab = std::stof(v);
        else if (k == "r_tab")
            T.rTab = std::stof(v);

        else if (k == "frame_padding_x")
            T.framePadding.x = std::stof(v);
        else if (k == "frame_padding_y")
            T.framePadding.y = std::stof(v);

        else if (sscanf_s(k.c_str(), "color[%d]", &idx) == 1)
        {
            float r = 0, g = 0, b = 0, a = 0;
            sscanf_s(v.c_str(), "%f,%f,%f,%f", &r, &g, &b, &a);
            if (idx >= 0 && idx < ImGuiCol_COUNT)
                T.colors[idx] = ImVec4(r, g, b, a);
        }

        else if (k == "font_scale")
            T.fontScale = std::stof(v);
    }
    return true;
}

// ----------------- UI + Last Used Persistence -----------------
void ListPresetFiles(std::vector<std::string>& outNames)
{
    outNames.clear();
    for (auto& e : std::filesystem::directory_iterator(PresetDir()))
    {
        if (!e.is_regular_file())
            continue;

        if (e.path().extension() == ".style")
            outNames.push_back(e.path().stem().string());
    }
    std::sort(outNames.begin(), outNames.end());
}

static std::filesystem::path LastUsedPath()
{
    return PresetDir() / "last_used.style"; // just a small text file with the name or token
}

static void SaveLastUsedName(const std::string& name)
{
    std::ofstream out(LastUsedPath(), std::ios::trunc);
    if (out)
        out << name;
}

static bool LoadLastUsedName(std::string& outName)
{
    std::ifstream in(LastUsedPath());
    if (!in)
        return false;

    std::getline(in, outName);
    return !outName.empty();
}

bool ApplyThemePresetByName(const std::string& name)
{
    ThemePreset theme;

    if (name == "__DEFAULT__")
    {
        theme = MakeDefaultPreset();
    }
    else
    {
        if (!LoadPresetFromFile(theme, name))
            return false;
    }

    theme.ApplyToImGui();

    Config::ui.themePreset = name;
    SaveLastUsedName(name);

    // If the Theme Editor was already opened, its static `preset`
    // object needs to be synchronized the next time it renders.
    g_PendingThemePreset = name;
    g_HasPendingThemePreset = true;

    return true;
}

namespace
{
    bool ResetCardButton(const char* id, const char* label)
    {
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::PushID(id);
        const bool pressed = ImGui::Button(label, ImVec2(-FLT_MIN, 0.0f));
        ImGui::PopID();

        return pressed;
    }

    void ResetOpacityGlobalWindows(ThemePreset& preset)
    {
        const ThemePreset defaults = MakeDefaultPreset();

        preset.alpha = defaults.alpha;
        preset.aWin = defaults.aWin;
        preset.aChild = defaults.aChild;
        preset.aTitle = defaults.aTitle;
    }

    void ResetOpacityControlsPopups(ThemePreset& preset)
    {
        const ThemePreset defaults = MakeDefaultPreset();

        preset.aFrame = defaults.aFrame;
        preset.aPopup = defaults.aPopup;
        preset.aMenu = defaults.aMenu;
    }

    void ResetRoundingWindows(ThemePreset& preset)
    {
        const ThemePreset defaults = MakeDefaultPreset();

        preset.rWin = defaults.rWin;
        preset.rChild = defaults.rChild;
        preset.rPopup = defaults.rPopup;
    }

    void ResetRoundingControls(ThemePreset& preset)
    {
        const ThemePreset defaults = MakeDefaultPreset();

        preset.rFrame = defaults.rFrame;
        preset.rScroll = defaults.rScroll;
        preset.rGrab = defaults.rGrab;
        preset.rTab = defaults.rTab;
    }

    void ResetFramePadding(ThemePreset& preset)
    {
        const ThemePreset defaults = MakeDefaultPreset();
        preset.framePadding = defaults.framePadding;
    }

    void ResetUiScale(ThemePreset& preset)
    {
        const ThemePreset defaults = MakeDefaultPreset();
        preset.fontScale = defaults.fontScale;
    }

    enum class ThemeColorGroup
    {
        TextBackgrounds,
        Controls,
        Navigation,
        BordersTables,
        ScrollResize,
        Other
    };

    bool ContainsName(const char* name, const char* value)
    {
        return name && value && std::strstr(name, value) != nullptr;
    }

    ThemeColorGroup GetThemeColorGroup(const char* name)
    {
        if (ContainsName(name, "Text") ||
            ContainsName(name, "WindowBg") ||
            ContainsName(name, "ChildBg") ||
            ContainsName(name, "PopupBg") ||
            ContainsName(name, "TitleBg") ||
            ContainsName(name, "MenuBarBg"))
        {
            return ThemeColorGroup::TextBackgrounds;
        }

        if (ContainsName(name, "FrameBg") || ContainsName(name, "Button") || ContainsName(name, "CheckMark") || ContainsName(name, "SliderGrab"))
        {
            return ThemeColorGroup::Controls;
        }

        if (ContainsName(name, "Header") || ContainsName(name, "Tab") || ContainsName(name, "Nav"))
        {
            return ThemeColorGroup::Navigation;
        }

        if (ContainsName(name, "Border") || ContainsName(name, "Separator") || ContainsName(name, "Table"))
        {
            return ThemeColorGroup::BordersTables;
        }

        if (ContainsName(name, "Scrollbar") || ContainsName(name, "ResizeGrip"))
        {
            return ThemeColorGroup::ScrollResize;
        }

        return ThemeColorGroup::Other;
    }

    void ResetColourGroup(ThemePreset& preset, ThemeColorGroup group)
    {
        const ThemePreset defaults = MakeDefaultPreset();

        for (int i = 0; i < ImGuiCol_COUNT; ++i)
        {
            const char* name = ImGui::GetStyleColorName(i);

            if (GetThemeColorGroup(name) == group)
                preset.colors[i] = defaults.colors[i];
        }
    }

    void RenderThemeColorCard(const char* id, const char* title, ThemePreset& preset, ThemeColorGroup group)
    {
        if (MenuUI::BeginCard(id, title))
        {
            for (int i = 0; i < ImGuiCol_COUNT; ++i)
            {
                const char* name = ImGui::GetStyleColorName(i);

                if (GetThemeColorGroup(name) != group)
                    continue;

                MenuUI::ColorRow(name, name, preset.colors[i]);
            }

            if (ResetCardButton("ResetColours", "Reset Card to Default"))
                ResetColourGroup(preset, group);
        }

        MenuUI::EndCard();
    }

    void RenderOpacityTab(ThemePreset& preset)
    {
        MenuUI::BeginTwoColumnGrid("##ThemeOpacityGrid");

        if (MenuUI::BeginCard("##ThemeOpacityGlobal", "Global & Windows"))
        {
            MenuUI::SliderFloat("GlobalAlpha", "Global Alpha", &preset.alpha, 0.20f, 1.00f, "%.2f");
            MenuUI::SliderFloat("WindowAlpha", "Window Background", &preset.aWin, 0.10f, 1.00f, "%.2f");
            MenuUI::SliderFloat("ChildAlpha", "Child Background", &preset.aChild, 0.10f, 1.00f, "%.2f");
            MenuUI::SliderFloat("TitleAlpha", "Title Background", &preset.aTitle, 0.10f, 1.00f, "%.2f");

            if (ResetCardButton("OpacityGlobalWindows", "Reset Card to Default"))
                ResetOpacityGlobalWindows(preset);
        }
        MenuUI::EndCard();

        MenuUI::NextGridColumn();

        if (MenuUI::BeginCard("##ThemeOpacityControls", "Controls & Popups"))
        {
            MenuUI::SliderFloat("FrameAlpha", "Frame Background", &preset.aFrame, 0.10f, 1.00f, "%.2f");
            MenuUI::SliderFloat("PopupAlpha", "Popup Background", &preset.aPopup, 0.10f, 1.00f, "%.2f");
            MenuUI::SliderFloat("MenuAlpha", "Menu Bar Background", &preset.aMenu, 0.10f, 1.00f, "%.2f");

            if (ResetCardButton("OpacityControlsPopups", "Reset Card to Default"))
                ResetOpacityControlsPopups(preset);
        }
        MenuUI::EndCard();

        MenuUI::EndTwoColumnGrid();
    }

    void RenderRoundingTab(ThemePreset& preset)
    {
        MenuUI::BeginTwoColumnGrid("##ThemeRoundingGrid");

        if (MenuUI::BeginCard("##ThemeRoundingWindows", "Windows"))
        {
            MenuUI::SliderFloat("WindowRounding", "Window", &preset.rWin, 0.0f, 20.0f, "%.1f");
            MenuUI::SliderFloat("ChildRounding", "Child", &preset.rChild, 0.0f, 20.0f, "%.1f");
            MenuUI::SliderFloat("PopupRounding", "Popup", &preset.rPopup, 0.0f, 20.0f, "%.1f");

            if (ResetCardButton("RoundingWindows", "Reset Card to Default"))
                ResetRoundingWindows(preset);
        }
        MenuUI::EndCard();

        MenuUI::NextGridColumn();

        if (MenuUI::BeginCard("##ThemeRoundingControls", "Controls"))
        {
            MenuUI::SliderFloat("FrameRounding", "Frame", &preset.rFrame, 0.0f, 20.0f, "%.1f");
            MenuUI::SliderFloat("ScrollbarRounding", "Scrollbar", &preset.rScroll, 0.0f, 20.0f, "%.1f");
            MenuUI::SliderFloat("GrabRounding", "Grab", &preset.rGrab, 0.0f, 20.0f, "%.1f");
            MenuUI::SliderFloat("TabRounding", "Tab", &preset.rTab, 0.0f, 20.0f, "%.1f");

            if (ResetCardButton("RoundingControls", "Reset Card to Default"))
                ResetRoundingControls(preset);
        }
        MenuUI::EndCard();

        MenuUI::EndTwoColumnGrid();
    }

    void RenderLayoutTab(ThemePreset& preset)
    {
        MenuUI::BeginTwoColumnGrid("##ThemeLayoutGrid");

        if (MenuUI::BeginCard("##ThemeLayoutPadding", "Frame Padding"))
        {
            MenuUI::SliderFloat("FramePaddingX", "Horizontal", &preset.framePadding.x, 0.0f, 20.0f, "%.1f px");
            MenuUI::SliderFloat("FramePaddingY", "Vertical", &preset.framePadding.y, 0.0f, 20.0f, "%.1f px");

            if (ResetCardButton("FramePadding", "Reset Card to Default"))
                ResetFramePadding(preset);
        }
        MenuUI::EndCard();

        MenuUI::NextGridColumn();

        if (MenuUI::BeginCard("##ThemeLayoutScale", "Scale"))
        {
            MenuUI::SliderFloat("UiScale", "UI Scale", &preset.fontScale, 0.50f, 2.00f, "%.2f");
            ImGui::TextDisabled("Applies globally to the ImGui interface.");

            if (ResetCardButton("UiScale", "Reset Card to Default"))
                ResetUiScale(preset);
        }
        MenuUI::EndCard();

        MenuUI::EndTwoColumnGrid();
    }

    void RenderColoursTab(ThemePreset& preset)
    {
        MenuUI::BeginTwoColumnGrid("##ThemeColoursGrid");

        RenderThemeColorCard("##ThemeColoursTextBg", "Text & Backgrounds", preset, ThemeColorGroup::TextBackgrounds);
        RenderThemeColorCard("##ThemeColoursControls", "Controls", preset, ThemeColorGroup::Controls);
        RenderThemeColorCard("##ThemeColoursScroll", "Scroll & Resize", preset, ThemeColorGroup::ScrollResize);

        MenuUI::NextGridColumn();

        RenderThemeColorCard("##ThemeColoursNavigation", "Navigation & Tabs", preset, ThemeColorGroup::Navigation);
        RenderThemeColorCard("##ThemeColoursBorders", "Borders & Tables", preset, ThemeColorGroup::BordersTables);
        RenderThemeColorCard("##ThemeColoursOther", "Other", preset, ThemeColorGroup::Other);

        MenuUI::EndTwoColumnGrid();
    }

    void RenderThemeConfigTab(ThemePreset& preset, char* presetName, int presetNameCapacity, int& selected, std::vector<std::string>& files)
    {
        MenuUI::BeginTwoColumnGrid("##ThemeConfigGrid");

        if (MenuUI::BeginCard("##SaveThemeCard", "Save Preset"))
        {
            if (ImGui::BeginTable("##SaveThemeRow", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoSavedSettings))
            {
                ImGui::TableSetupColumn("##Name", ImGuiTableColumnFlags_WidthStretch, 1.0f);
                ImGui::TableSetupColumn("##Save", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight());
                ImGui::TableNextRow();

                ImGui::TableSetColumnIndex(0);
                ImGui::SetNextItemWidth(-FLT_MIN);
                ImGui::InputTextWithHint("##preset_name", "Preset name", presetName, presetNameCapacity);

                ImGui::TableSetColumnIndex(1);
                const float iconSize = ImGui::GetFrameHeight();

                if (IconButton("save_preset", ICON_SAVE, ImVec2(iconSize, iconSize)))
                {
                    if (presetName[0] != '\0' && SavePresetToFile(preset, presetName))
                    {
                        SaveLastUsedName(presetName);
                        Config::ui.themePreset = presetName;

                        ListPresetFiles(files);
                        auto it = std::find(files.begin(), files.end(), presetName);
                        selected = it != files.end() ? static_cast<int>(std::distance(files.begin(), it)) : -1;
                    }
                }

                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("Save preset");

                ImGui::EndTable();
            }
        }
        MenuUI::EndCard();

        if (MenuUI::BeginCard("##ManageThemeCard", "Manage Presets"))
        {
            const char* current = selected >= 0 && selected < static_cast<int>(files.size())
                ? files[selected].c_str()
                : "Select preset";

            if (ImGui::BeginTable("##ManageThemeRow", 4, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoSavedSettings))
            {
                const float iconSize = ImGui::GetFrameHeight();

                ImGui::TableSetupColumn("##Preset", ImGuiTableColumnFlags_WidthStretch, 1.0f);
                ImGui::TableSetupColumn("##Refresh", ImGuiTableColumnFlags_WidthFixed, iconSize);
                ImGui::TableSetupColumn("##Load", ImGuiTableColumnFlags_WidthFixed, iconSize);
                ImGui::TableSetupColumn("##Default", ImGuiTableColumnFlags_WidthFixed, iconSize);
                ImGui::TableNextRow();

                ImGui::TableSetColumnIndex(0);
                ImGui::SetNextItemWidth(-FLT_MIN);

                if (ImGui::BeginCombo("##preset_combo", current))
                {
                    for (int i = 0; i < static_cast<int>(files.size()); ++i)
                    {
                        const bool isSelected = selected == i;

                        if (ImGui::Selectable(files[i].c_str(), isSelected))
                            selected = i;

                        if (isSelected)
                            ImGui::SetItemDefaultFocus();
                    }

                    ImGui::EndCombo();
                }

                ImGui::TableSetColumnIndex(1);

                if (IconButton("refresh_presets", ICON_RELOAD_SPINNER, ImVec2(iconSize, iconSize)))
                {
                    std::string previousSelection;

                    if (selected >= 0 && selected < static_cast<int>(files.size()))
                        previousSelection = files[selected];

                    ListPresetFiles(files);
                    selected = -1;

                    if (!previousSelection.empty())
                    {
                        auto it = std::find(files.begin(), files.end(), previousSelection);

                        if (it != files.end())
                            selected = static_cast<int>(std::distance(files.begin(), it));
                    }
                }

                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("Refresh preset list");

                ImGui::TableSetColumnIndex(2);

                if (IconButton("load_preset", ICON_LOAD, ImVec2(iconSize, iconSize)))
                {
                    if (selected >= 0 && selected < static_cast<int>(files.size()))
                    {
                        const std::string& name = files[selected];

                        if (LoadPresetFromFile(preset, name))
                        {
                            preset.ApplyToImGui();
                            SaveLastUsedName(name);
                            Config::ui.themePreset = name;
                        }
                    }
                }

                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("Load preset");

                ImGui::TableSetColumnIndex(3);

                if (IconButton("default_preset", ICON_HOME, ImVec2(iconSize, iconSize)))
                {
                    preset = MakeDefaultPreset();
                    preset.ApplyToImGui();
                    selected = -1;
                    SaveLastUsedName("__DEFAULT__");
                    Config::ui.themePreset = "__DEFAULT__";
                }

                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("Restore default preset");

                ImGui::EndTable();
            }
        }
        MenuUI::EndCard();

        MenuUI::NextGridColumn();

        if (MenuUI::BeginCard("##CurrentThemeCard", "Current"))
        {
            if (ImGui::BeginTable("##CurrentThemeState", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoSavedSettings))
            {
                ImGui::TableSetupColumn("##Label", ImGuiTableColumnFlags_WidthFixed, 90.0f);
                ImGui::TableSetupColumn("##Value", ImGuiTableColumnFlags_WidthStretch, 1.0f);

                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextDisabled("Preset");
                ImGui::TableSetColumnIndex(1);

                if (Config::ui.themePreset == "__DEFAULT__")
                    ImGui::TextDisabled("Default");
                else
                    ImGui::TextUnformatted(Config::ui.themePreset.c_str());

                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextDisabled("UI Scale");
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%.2f", preset.fontScale);

                ImGui::EndTable();
            }
        }
        MenuUI::EndCard();

        MenuUI::EndTwoColumnGrid();

        if (MenuUI::BeginCard("##ThemeGlobalDefaultsCard", "Global Defaults"))
        {
            ImGui::TextDisabled("Reset every theme setting back to the built-in default preset.");

            if (ResetCardButton("EntireTheme", "Reset Entire Theme to Default"))
            {
                preset = MakeDefaultPreset();
                preset.ApplyToImGui();
                selected = -1;
                SaveLastUsedName("__DEFAULT__");
                Config::ui.themePreset = "__DEFAULT__";
            }
        }
        MenuUI::EndCard();
    }
}

void DrawStyleEditor()
{
    static bool initialized = false;
    static ThemePreset preset;
    static char presetName[128] = "MyPreset";
    static int selected = -1;
    static std::vector<std::string> files;
    static int selectedTab = 0;

    if (!initialized)
    {
        ListPresetFiles(files);

        std::string last;

        if (LoadLastUsedName(last))
        {
            if (last == "__DEFAULT__")
            {
                preset = MakeDefaultPreset();
                preset.ApplyToImGui();
                Config::ui.themePreset = "__DEFAULT__";
            }
            else if (LoadPresetFromFile(preset, last))
            {
                preset.ApplyToImGui();
                Config::ui.themePreset = last;

                auto it = std::find(files.begin(), files.end(), last);

                if (it != files.end())
                    selected = static_cast<int>(std::distance(files.begin(), it));
            }
            else
            {
                preset = MakeDefaultPreset();
                preset.ApplyToImGui();
                Config::ui.themePreset = "__DEFAULT__";
                SaveLastUsedName("__DEFAULT__");
            }
        }
        else
        {
            preset = MakeDefaultPreset();
            preset.ApplyToImGui();
            Config::ui.themePreset = "__DEFAULT__";
            SaveLastUsedName("__DEFAULT__");
        }

        initialized = true;
    }

    if (g_HasPendingThemePreset)
    {
        ListPresetFiles(files);

        if (g_PendingThemePreset == "__DEFAULT__")
        {
            preset = MakeDefaultPreset();
            selected = -1;
        }
        else if (LoadPresetFromFile(preset, g_PendingThemePreset))
        {
            auto it = std::find(files.begin(), files.end(), g_PendingThemePreset);
            selected = it != files.end() ? static_cast<int>(std::distance(files.begin(), it)) : -1;
        }

        g_HasPendingThemePreset = false;
    }

    static constexpr const char* tabs[] =
        {"Opacity", "Rounding", "Layout", "Colours", "Config"};

    RenderSubTabSelector("##ThemeEditorSelector", tabs, selectedTab);

    MenuUI::BeginCompactContent();

    switch (selectedTab)
    {
    case 0:
        RenderOpacityTab(preset);
        break;

    case 1:
        RenderRoundingTab(preset);
        break;

    case 2:
        RenderLayoutTab(preset);
        break;

    case 3:
        RenderColoursTab(preset);
        break;

    case 4:
        RenderThemeConfigTab(preset, presetName, IM_ARRAYSIZE(presetName), selected, files);
        break;

    default:
        selectedTab = 0;
        break;
    }

    MenuUI::EndCompactContent();

    // Apply after compact-content style overrides are popped so the edited
    // theme remains the actual global ImGui style for the next frame.
    preset.ApplyToImGui();
}
