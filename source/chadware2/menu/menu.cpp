#include "menu.h"

#include "skinchanger/skinchanger_menu.h"
#include "themes/editor.h"
#include "settings/settings.h"
#include "../features/model_preview/model_preview.h"
#include "../features/movement/bhop.h"

Menu::Menu() : activeTab(0), showMenu(false) {}

void Menu::init(HWND& window, ID3D11Device* pDevice, ID3D11DeviceContext* pContext, ID3D11RenderTargetView*)
{
    gameWindow = window;

    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags = ImGuiConfigFlags_NoMouseCursorChange;

    ImGui_ImplWin32_Init(window);
    ImGui_ImplDX11_Init(pDevice, pContext);

    LoadFonts(true, 26.0f, 26.0f, 18.0f, 18.0f);

    ThemePreset defaultStyling = MakeDefaultPreset();
    defaultStyling.ApplyToImGui();
    ImGui::GetStyle().FramePadding = ImVec2(10.0f, 8.0f);
}

void Menu::CenterCursor()
{
    if (!gameWindow)
        return;

    RECT clientRect{};
    if (!GetClientRect(gameWindow, &clientRect))
        return;

    POINT center{(clientRect.right - clientRect.left) / 2, (clientRect.bottom - clientRect.top) / 2};
    if (!ClientToScreen(gameWindow, &center))
        return;

    SetCursorPos(center.x, center.y);
}

void Menu::render()
{
    if (!showMenu)
        return;

    const ImVec2 kMin(900, 520);
    ImGui::SetNextWindowSize(ImVec2(900, 520), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints(kMin, ImVec2(FLT_MAX, FLT_MAX));

    ImGui::Begin("ChadWare2", &showMenu, ImGuiWindowFlags_NoCollapse);
    const char* text = "Made with <3 by 0xBC";

    if (centerCursorPending)
    {
        CenterCursor();
        centerCursorPending = false;
    }

    const ImVec2 windowPos = ImGui::GetWindowPos();
    const ImVec2 windowSize = ImGui::GetWindowSize();
    const ImVec2 textSize = ImGui::CalcTextSize(text);
    const float titleBarHeight = ImGui::GetFrameHeight();
    const float closeButtonWidth = titleBarHeight;
    const ImVec2 textPos(
        windowPos.x + windowSize.x - closeButtonWidth - textSize.x - 8.0f,
        windowPos.y + (titleBarHeight - textSize.y) * 0.5f);

    ImGui::GetForegroundDrawList()->AddText(textPos, ImGui::GetColorU32(ImGuiCol_Text), text);

    RenderMenu();
    ImGui::End();

    // The title bar X writes showMenu=false inside ImGui::Begin. Tear the preview
    // down immediately instead of waiting for the inactivity timeout.
    if (!showMenu)
        ModelPreview::Close();
}

void Menu::RenderMenu()
{
    constexpr float sidebarWidth = 230.0f;
    const int previousTab = activeTab;

    ImGui::BeginChild("##sidebar", ImVec2(sidebarWidth, 0), true);
    ImGui::TextDisabled("CS2 Utilities");
    ImGui::Spacing();

    if (NavButton(ICON_SKINS, "Skins", activeTab == 0))
        activeTab = 0;
    if (NavButton(ICON_THEME, "Theme Editor", activeTab == 1))
        activeTab = 1;
    if (NavButton(ICON_SETTINGS, "Settings", activeTab == 2))
        activeTab = 2;

    if (previousTab == 0 && activeTab != 0)
        ModelPreview::Close();

    ImGui::EndChild();
    ImGui::SameLine();

    ImGui::BeginChild("##content", ImVec2(0, 0), true);
    ImGui::SeparatorText("Movement");

    bool bhop = Bhop::bhopEnabled.load();
    if (ImGui::Checkbox("Enable Bunnyhop", &bhop))
        Bhop::bhopEnabled.store(bhop);

    bool strafe = Bhop::autoStrafeEnabled.load();
    if (ImGui::Checkbox("Auto Strafe (Air)", &strafe))
        Bhop::autoStrafeEnabled.store(strafe);
    switch (activeTab)
    {
    case 0:
        IconText(ICON_SKINS, "Skins");
        ImGui::Separator();
        RenderSkinChangerMenu();
        break;
    case 1:
        IconText(ICON_THEME, "Theme Editor");
        ImGui::Separator();
        RenderThemeEditor();
        break;
    case 2:
        IconText(ICON_SETTINGS, "Settings");
        ImGui::Separator();
        RenderSettingsEditor();
        break;
    default:
        activeTab = 0;
        break;
    }

    ImGui::EndChild();
}

void Menu::toggleMenu()
{
    showMenu = !showMenu;
    centerCursorPending = showMenu;

    if (!showMenu)
        ModelPreview::Close();
}
