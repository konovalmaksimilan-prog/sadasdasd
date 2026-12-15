#pragma once

#include <stdio.h>
#include <imgui.h>

#include "../../menu/fonts/Outfit_Regular_compressed.h"
#include "../../menu/fonts/Outfit_Bold_compressed.h"
#include "../../menu/fonts/IonIcons_compressed.h"
#include "../../menu/fonts/MaterialSymbolsRounded_compressed.h"

inline const ImWchar* GetCyrillicUiRanges()
{
    static const ImWchar ranges[] = {
        0x0020, 0x00FF, // Basic Latin + Latin Supplement (включая «»)
        0x0400, 0x045F, // Cyrillic
        0x0490, 0x04FF, // Cyrillic Supplement
        0x2000, 0x206F, // General Punctuation (—, …)
        0x2116, 0x2116, // №
        0
    };
    return ranges;
}
inline ImFont* g_FontRegular = nullptr;
inline ImFont* g_FontBold = nullptr;
inline ImFont* g_FontContentRegular = nullptr;
inline ImFont* g_FontContentBold = nullptr;
inline ImFont* g_FontIcons = nullptr;

inline const ImWchar* GetMaterialSymbolRanges()
{
#ifdef IMGUI_USE_WCHAR32
    static const ImWchar ranges[] = {0xE000, 0xF8FF, 0xF0000, 0xFFFFD, 0};
#else
    static const ImWchar ranges[] = {0xE000, 0xF8FF, 0};
#endif

    return ranges;
}

inline void MergeMaterialSymbols(ImGuiIO& io, ImFont* targetFont, float sizeIcons)
{
    if (!targetFont)
        return;

    ImFontConfig cfg{};
    cfg.MergeMode = true;
    cfg.DstFont = targetFont;
    cfg.GlyphMinAdvanceX = sizeIcons;
    cfg.GlyphMaxAdvanceX = sizeIcons;
    cfg.GlyphOffset = ImVec2(0.0f, 0.0f);

    snprintf(cfg.Name, sizeof(cfg.Name), "Material Symbols Rounded, %.0fpx", sizeIcons);
    io.Fonts->AddFontFromMemoryCompressedTTF(MaterialSymbolsRounded_compressed_data, MaterialSymbolsRounded_compressed_size, sizeIcons, &cfg, GetMaterialSymbolRanges());
}

inline ImFont* AddOutfitRegular(ImGuiIO& io, float size, bool mergeIcons, float iconSize, const char* namePrefix)
{
    ImFontConfig cfg{};
    cfg.OversampleH = cfg.OversampleV = 2;

    snprintf(cfg.Name, sizeof(cfg.Name), "%s, %.0fpx", namePrefix, size);

    ImFont* font = io.Fonts->AddFontFromMemoryCompressedTTF(
        Outfit_Regular_compressed_data,
        Outfit_Regular_compressed_size,
        size,
        &cfg,
        GetCyrillicUiRanges());

    if (font)
    {
        ImFontConfig cyrCfg{};
        cyrCfg.MergeMode = true;
        cyrCfg.OversampleH = cfg.OversampleH;
        cyrCfg.OversampleV = cfg.OversampleV;
        cyrCfg.RasterizerMultiply = cfg.RasterizerMultiply;
        io.Fonts->AddFontFromFileTTF(
            "C:\\Windows\\Fonts\\segoeui.ttf",
            size,
            &cyrCfg,
            GetCyrillicUiRanges());
    }

    if (mergeIcons)
        MergeMaterialSymbols(io, font, iconSize);

    return font;
}

inline ImFont* AddOutfitBold(ImGuiIO& io, float size, bool mergeIcons, float iconSize, const char* namePrefix)
{
    ImFontConfig cfg{};
    cfg.OversampleH = cfg.OversampleV = 2;
    cfg.RasterizerMultiply = 1.10f;

    snprintf(cfg.Name, sizeof(cfg.Name), "%s, %.0fpx", namePrefix, size);

    ImFont* font = io.Fonts->AddFontFromMemoryCompressedTTF(
        Outfit_Regular_compressed_data,
        Outfit_Regular_compressed_size,
        size,
        &cfg,
        GetCyrillicUiRanges());

    if (font)
    {
        ImFontConfig cyrCfg{};
        cyrCfg.MergeMode = true;
        cyrCfg.OversampleH = cfg.OversampleH;
        cyrCfg.OversampleV = cfg.OversampleV;
        cyrCfg.RasterizerMultiply = cfg.RasterizerMultiply;
        io.Fonts->AddFontFromFileTTF(
            "C:\\Windows\\Fonts\\segoeui.ttf",
            size,
            &cyrCfg,
            GetCyrillicUiRanges());
    }

    if (mergeIcons)
        MergeMaterialSymbols(io, font, iconSize);

    return font;
}

inline void LoadFonts(bool mergeIconsIntoText, float sizeMain, float sizeIcons, float sizeContent = 18.0f, float sizeContentIcons = 18.0f)
{
    ImGuiIO& io = ImGui::GetIO();

    io.Fonts->Clear();
    g_FontRegular = nullptr;
    g_FontBold = nullptr;
    g_FontContentRegular = nullptr;
    g_FontContentBold = nullptr;
    g_FontIcons = nullptr;

    g_FontRegular = AddOutfitRegular(io, sizeMain, mergeIconsIntoText, sizeIcons, "Outfit Regular");
    g_FontBold = AddOutfitBold(io, sizeMain, mergeIconsIntoText, sizeIcons, "Outfit Bold");

    g_FontContentRegular = AddOutfitRegular(io, sizeContent, mergeIconsIntoText, sizeContentIcons, "Outfit Content Regular");
    g_FontContentBold = AddOutfitBold(io, sizeContent, mergeIconsIntoText, sizeContentIcons, "Outfit Content Bold");

    if (!mergeIconsIntoText)
    {
        ImFontConfig cfg{};
        cfg.GlyphMinAdvanceX = sizeIcons;
        cfg.GlyphMaxAdvanceX = sizeIcons;
        cfg.GlyphOffset = ImVec2(0.0f, 0.0f);

        snprintf(cfg.Name, sizeof(cfg.Name), "Material Symbols Rounded, %.0fpx", sizeIcons);

        g_FontIcons = io.Fonts->AddFontFromMemoryCompressedTTF(MaterialSymbolsRounded_compressed_data, MaterialSymbolsRounded_compressed_size, sizeIcons, &cfg, GetMaterialSymbolRanges());
    }

    io.FontDefault = g_FontRegular ? g_FontRegular : g_FontBold;
}
