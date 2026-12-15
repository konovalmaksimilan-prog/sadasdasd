#pragma once

#include <Windows.h>
#include <d3d11.h>
#include <span>
#include <algorithm>
#include <cstdio>

#include "../../../external/imgui/imgui.h"
#include "../../../external/imgui/imgui_impl_dx11.h"
#include "../../../external/imgui/imgui_impl_win32.h"

#include "fonts/LoadFonts.hpp"

struct IconGlyph
{
    ImWchar codepoint;
    ImVec2 offset = ImVec2(0.0f, 0.0f);
};

// General UI
inline constexpr IconGlyph ICON_HOME = {0xE9B2};
inline constexpr IconGlyph ICON_INFO = {0xE88E};
inline constexpr IconGlyph ICON_EDIT_PENCIL = {0xF097};
inline constexpr IconGlyph ICON_EDIT_SLIDERS = {0xE429};
inline constexpr IconGlyph ICON_RELOAD_SPINNER = {0xE5D5};
inline constexpr IconGlyph ICON_RELOAD_SPINNER_2 = {0xF053};
inline constexpr IconGlyph ICON_SEARCH_MAGNIFIER = {0xEF7A};
inline constexpr IconGlyph ICON_SETTINGS_COG = {0xE8B8};
inline constexpr IconGlyph ICON_CLOSE = {0xE5CD};

// Navigation
inline constexpr IconGlyph ICON_CHEVRON_DOWN = {0xE5CF};
inline constexpr IconGlyph ICON_CHEVRON_LEFT = {0xE5CB};
inline constexpr IconGlyph ICON_CHEVRON_RIGHT = {0xE5CC};
inline constexpr IconGlyph ICON_CHEVRON_UP = {0xE5CE};
inline constexpr IconGlyph ICON_CANCEL_CROSS = {0xE5CD};

// Notifications

// Presets
inline constexpr IconGlyph ICON_SAVE = {0xE161};
inline constexpr IconGlyph ICON_FOLDER_OPEN = {0xE2C8};
inline constexpr IconGlyph ICON_LOAD = {0xE2C4};

// CS2 menu tabs
inline constexpr IconGlyph ICON_SKINS = {0xE273};
inline constexpr IconGlyph ICON_THEME = {0xE40A};
inline constexpr IconGlyph ICON_SETTINGS = {0xE8B8};

class Menu
{
public:
    Menu();

    void init(HWND& window, ID3D11Device* pDevice, ID3D11DeviceContext* pContext, ID3D11RenderTargetView* mainRenderTargetView);
    void render();
    void toggleMenu();

    bool showMenu;

private:
    void RenderMenu();
    void CenterCursor();

    int activeTab;

    HWND gameWindow = nullptr;
    bool centerCursorPending = false;
};

inline void DrawCenteredIcon(ImDrawList* drawList, ImFont* font, float fontSize, const IconGlyph& icon, const ImVec2& min, const ImVec2& max, ImU32 color)
{
    if (!drawList || !font)
        return;

    ImFontBaked* baked = font->GetFontBaked(fontSize);

    if (!baked)
        return;

    ImFontGlyph* glyph = baked->FindGlyphNoFallback(icon.codepoint);

    if (!glyph)
        return;

    const float glyphWidth = glyph->X1 - glyph->X0;
    const float glyphHeight = glyph->Y1 - glyph->Y0;
    const float boxWidth = max.x - min.x;
    const float boxHeight = max.y - min.y;

    ImVec2 pos(
        min.x + (boxWidth - glyphWidth) * 0.5f - glyph->X0 + icon.offset.x,
        min.y + (boxHeight - glyphHeight) * 0.5f - glyph->Y0 + icon.offset.y
    );

    font->RenderChar(drawList, fontSize, pos, color, icon.codepoint);
}

inline bool NavButton(const IconGlyph& icon, const char* label, bool selected)
{
    ImGuiStyle& style = ImGui::GetStyle();

    const float height = 42.0f;
    const float width = ImGui::GetContentRegionAvail().x;
    const ImVec2 size(width, height);

    ImGui::InvisibleButton(label, size);

    const bool hovered = ImGui::IsItemHovered();
    const bool held = ImGui::IsItemActive();
    const bool pressed = ImGui::IsItemClicked();

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();

    ImVec4 bg;

    if (selected)
        bg = held ? style.Colors[ImGuiCol_TabActive] : hovered ? style.Colors[ImGuiCol_TabHovered] : style.Colors[ImGuiCol_TabActive];
    else
        bg = held ? style.Colors[ImGuiCol_ButtonActive] : hovered ? style.Colors[ImGuiCol_ButtonHovered] : style.Colors[ImGuiCol_Button];

    drawList->AddRectFilled(min, max, ImGui::GetColorU32(bg), 10.0f);

    const ImU32 textColor = ImGui::GetColorU32(ImGuiCol_Text);
    const float leftPadding = style.FramePadding.x;
    const float iconAreaWidth = 28.0f;
    const float spacing = style.ItemInnerSpacing.x;
    const ImVec2 iconMin(min.x + leftPadding, min.y);
    const ImVec2 iconMax(min.x + leftPadding + iconAreaWidth, max.y);

    DrawCenteredIcon(drawList, ImGui::GetFont(), ImGui::GetFontSize(), icon, iconMin, iconMax, textColor);

    const ImVec2 textSize = ImGui::CalcTextSize(label);
    const ImVec2 textPos(iconMax.x + spacing, min.y + ((max.y - min.y) - textSize.y) * 0.5f);

    drawList->AddText(textPos, textColor, label);

    return pressed;
}

inline bool IconButton(const char* id, const IconGlyph& icon, const ImVec2& size)
{
    ImGui::PushID(id);

    const bool pressed = ImGui::Button("##icon", size);

    DrawCenteredIcon(
        ImGui::GetWindowDrawList(),
        ImGui::GetFont(),
        ImGui::GetFontSize(),
        icon,
        ImGui::GetItemRectMin(),
        ImGui::GetItemRectMax(),
        ImGui::GetColorU32(ImGuiCol_Text));

    ImGui::PopID();

    return pressed;
}

inline void IconText(const IconGlyph& icon, const char* text)
{
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    ImFont* font = ImGui::GetFont();
    const float fontSize = ImGui::GetFontSize();
    const float lineHeight = ImGui::GetTextLineHeight();
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const ImVec2 textSize = ImGui::CalcTextSize(text);
    const float iconAreaWidth = lineHeight;
    const float spacing = ImGui::GetStyle().ItemInnerSpacing.x;

    DrawCenteredIcon(drawList, font, fontSize, icon, start, ImVec2(start.x + iconAreaWidth, start.y + lineHeight), ImGui::GetColorU32(ImGuiCol_Text));

    const ImVec2 textPos(start.x + iconAreaWidth + spacing, start.y + (lineHeight - textSize.y) * 0.5f);
    drawList->AddText(textPos, ImGui::GetColorU32(ImGuiCol_Text), text);

    ImGui::Dummy(ImVec2(iconAreaWidth + spacing + textSize.x, lineHeight));
}

inline void RenderSubTabSelector(const char* id, std::span<const char* const> tabs, int& selectedTab, float height = 42.0f)
{
    if (tabs.empty())
        return;

    selectedTab = std::clamp(selectedTab, 0, static_cast<int>(tabs.size()) - 1);

    ImGui::Spacing();

    const ImGuiStyle& style = ImGui::GetStyle();
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const float width = std::max(1.0f, ImGui::GetWindowSize().x - (style.WindowPadding.x * 2.0f) - style.ScrollbarSize);
    const float tabWidth = width / static_cast<float>(tabs.size());
    const float rounding = style.FrameRounding;

    ImGui::InvisibleButton(id, ImVec2(width, height));

    const bool hovered = ImGui::IsItemHovered();
    const ImVec2 mousePos = ImGui::GetIO().MousePos;
    int hoveredTab = -1;

    if (hovered)
    {
        hoveredTab = static_cast<int>((mousePos.x - pos.x) / tabWidth);
        hoveredTab = std::clamp(hoveredTab, 0, static_cast<int>(tabs.size()) - 1);
    }

    if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && hoveredTab >= 0)
        selectedTab = hoveredTab;

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImU32 inactiveColor = ImGui::GetColorU32(ImGuiCol_Button);
    const ImU32 inactiveHoverColor = ImGui::GetColorU32(ImGuiCol_ButtonHovered);
    const ImU32 activeColor = ImGui::GetColorU32(ImGuiCol_ButtonActive);
    const ImU32 textColor = ImGui::GetColorU32(ImGuiCol_Text);
    const ImU32 borderColor = ImGui::GetColorU32(ImGuiCol_Border);
    const ImVec2 selectorMax(pos.x + width, pos.y + height);

    draw->AddRectFilled(pos, selectorMax, inactiveColor, rounding);

    for (int i = 0; i < static_cast<int>(tabs.size()); ++i)
    {
        const float minX = pos.x + tabWidth * static_cast<float>(i);
        const float maxX = i == static_cast<int>(tabs.size()) - 1 ? pos.x + width : pos.x + tabWidth * static_cast<float>(i + 1);
        const ImVec2 tabMin(minX, pos.y);
        const ImVec2 tabMax(maxX, pos.y + height);
        const bool selected = selectedTab == i;
        const bool tabHovered = hoveredTab == i;

        if (selected || tabHovered)
        {
            const ImU32 fillColor = selected ? activeColor : inactiveHoverColor;
            ImDrawFlags roundingFlags = ImDrawFlags_None;

            if (tabs.size() == 1)
                roundingFlags = ImDrawFlags_RoundCornersAll;
            else if (i == 0)
                roundingFlags = ImDrawFlags_RoundCornersLeft;
            else if (i == static_cast<int>(tabs.size()) - 1)
                roundingFlags = ImDrawFlags_RoundCornersRight;

            draw->AddRectFilled(tabMin, tabMax, fillColor, rounding, roundingFlags);
        }

        const ImVec2 textSize = ImGui::CalcTextSize(tabs[i]);
        draw->AddText(ImVec2(minX + ((maxX - minX) - textSize.x) * 0.5f, pos.y + (height - textSize.y) * 0.5f), textColor, tabs[i]);
    }

    for (int i = 1; i < static_cast<int>(tabs.size()); ++i)
    {
        const float x = pos.x + tabWidth * static_cast<float>(i);
        draw->AddLine(ImVec2(x, pos.y), ImVec2(x, pos.y + height), borderColor);
    }

    draw->AddRect(pos, selectorMax, borderColor, rounding);

    ImGui::Spacing();
    ImGui::Spacing();
}

namespace MenuUI
{
    inline void BeginCompactContent()
    {
        if (g_FontContentRegular)
            ImGui::PushFont(g_FontContentRegular);

        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f, 3.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(7.0f, 5.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemInnerSpacing, ImVec2(5.0f, 4.0f));
    }

    inline void EndCompactContent()
    {
        ImGui::PopStyleVar(3);

        if (g_FontContentRegular)
            ImGui::PopFont();
    }

    inline void BeginTwoColumnGrid(const char* id)
    {
        ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(5.0f, 0.0f));

        ImGui::BeginTable(id, 2, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_NoSavedSettings);
        ImGui::TableSetupColumn("##Left", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("##Right", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
    }

    inline void NextGridColumn()
    {
        ImGui::TableSetColumnIndex(1);
    }

    inline void EndTwoColumnGrid()
    {
        ImGui::EndTable();
        ImGui::PopStyleVar();
    }

    inline bool BeginCard(const char* id, const char* title)
    {
        ImGuiStyle& style = ImGui::GetStyle();
        ImVec4 cardBg = style.Colors[ImGuiCol_FrameBg];
        cardBg.w *= 0.58f;

        ImGui::PushStyleColor(ImGuiCol_ChildBg, cardBg);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 9.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 1.0f);

        const bool visible = ImGui::BeginChild(id, ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

        if (visible)
        {
            if (g_FontContentBold)
                ImGui::PushFont(g_FontContentBold);

            ImGui::TextUnformatted(title);

            if (g_FontContentBold)
                ImGui::PopFont();

            ImGui::Separator();
            ImGui::Spacing();
        }

        return visible;
    }

    inline void EndCard()
    {
        ImGui::EndChild();
        ImGui::PopStyleVar(3);
        ImGui::PopStyleColor();
        ImGui::Dummy(ImVec2(0.0f, 5.0f));
    }

    inline bool BeginSizedCard(const char* id, const char* title, const ImVec2& size, ImGuiWindowFlags flags = ImGuiWindowFlags_None)
    {
        ImGuiStyle& style = ImGui::GetStyle();
        ImVec4 cardBg = style.Colors[ImGuiCol_FrameBg];
        cardBg.w *= 0.58f;

        ImGui::PushStyleColor(ImGuiCol_ChildBg, cardBg);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 9.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 1.0f);

        const bool visible = ImGui::BeginChild(id, size, ImGuiChildFlags_Borders, flags);

        if (visible)
        {
            if (g_FontContentBold)
                ImGui::PushFont(g_FontContentBold);

            ImGui::TextUnformatted(title);

            if (g_FontContentBold)
                ImGui::PopFont();

            ImGui::Separator();
            ImGui::Spacing();
        }

        return visible;
    }

    inline void EndSizedCard()
    {
        ImGui::EndChild();
        ImGui::PopStyleVar(3);
        ImGui::PopStyleColor();
    }

    inline bool ColorButtonPopup(const char* id, ImVec4& color, const ImVec4* previewColor = nullptr)
    {
        ImGui::PushID(id);

        const ImVec4 preview = previewColor ? *previewColor : color;
        const float size = ImGui::GetFrameHeight();
        const bool pressed = ImGui::ColorButton("##Colour", preview, ImGuiColorEditFlags_AlphaPreviewHalf, ImVec2(size, size));
        const ImVec2 buttonMin = ImGui::GetItemRectMin();
        const ImVec2 buttonMax = ImGui::GetItemRectMax();

        if (pressed)
            ImGui::OpenPopup("##ColourPopup");

        constexpr float popupWidth = 360.0f;
        constexpr float estimatedPopupHeight = 390.0f;

        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        const float workLeft = viewport->WorkPos.x + 8.0f;
        const float workTop = viewport->WorkPos.y + 8.0f;
        const float workRight = viewport->WorkPos.x + viewport->WorkSize.x - 8.0f;
        const float workBottom = viewport->WorkPos.y + viewport->WorkSize.y - 8.0f;

        float popupX = buttonMax.x - popupWidth;
        popupX = std::clamp(popupX, workLeft, std::max(workLeft, workRight - popupWidth));

        float popupY = buttonMax.y + 5.0f;

        if (popupY + estimatedPopupHeight > workBottom)
            popupY = std::max(workTop, buttonMin.y - estimatedPopupHeight - 5.0f);

        ImGui::SetNextWindowPos(ImVec2(popupX, popupY), ImGuiCond_Appearing);
        ImGui::SetNextWindowSizeConstraints(ImVec2(popupWidth, 0.0f), ImVec2(popupWidth, FLT_MAX));

        if (ImGui::BeginPopup("##ColourPopup", ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoSavedSettings))
        {
            if (g_FontContentBold)
                ImGui::PushFont(g_FontContentBold);

            ImGui::TextUnformatted("Colour");

            if (g_FontContentBold)
                ImGui::PopFont();

            ImGui::Separator();
            ImGui::Spacing();

            ImGui::SetNextItemWidth(-FLT_MIN);
            ImGui::ColorPicker4("##Picker", reinterpret_cast<float*>(&color), ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_DisplayRGB | ImGuiColorEditFlags_DisplayHSV | ImGuiColorEditFlags_DisplayHex);

            ImGui::EndPopup();
        }

        ImGui::PopID();
        return pressed;
    }

    inline bool ToggleRow(const char* id, const char* label, bool* value)
    {
        ImGui::PushID(id);
        const bool changed = ImGui::Checkbox(label, value);
        ImGui::PopID();
        return changed;
    }

    inline void RightAlignedValue(const char* text)
    {
        const float width = ImGui::CalcTextSize(text).x;
        ImGui::SameLine();
        ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowContentRegionMax().x - width));
        ImGui::TextDisabled("%s", text);
    }

    inline bool SliderFloat(const char* id, const char* label, float* value, float minValue, float maxValue, const char* valueFormat)
    {
        ImGui::PushID(id);
        ImGui::TextUnformatted(label);

        char valueText[64]{};
        snprintf(valueText, sizeof(valueText), valueFormat, *value);
        RightAlignedValue(valueText);

        ImGui::SetNextItemWidth(-FLT_MIN);
        const bool changed = ImGui::SliderFloat("##Slider", value, minValue, maxValue, "");
        ImGui::PopID();
        return changed;
    }

    inline float RightAlignedControlX(float width, float rightReserve = 0.0f)
    {
        return std::max(ImGui::GetCursorPosX(), ImGui::GetWindowContentRegionMax().x - rightReserve - width);
    }

    inline void ColorRow(const char* id, const char* label, ImVec4& color, const ImVec4* previewColor = nullptr)
    {
        ImGui::PushID(id);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label);
        ImGui::SameLine();

        const float buttonSize = ImGui::GetFrameHeight();
        ImGui::SetCursorPosX(RightAlignedControlX(buttonSize));
        ColorButtonPopup("Colour", color, previewColor);

        ImGui::PopID();
    }
}
