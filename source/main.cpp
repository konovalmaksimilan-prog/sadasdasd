#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <new>
#include <d3dcompiler.h>
#include <dxgi1_5.h>

#include "chadware2/features/unboxer/inventory_sync.h"

#include "includes.h"
#include "chadware2/chadware2.h"
#include "chadware2/hooks/hooks.h"
#include "chadware2/interfaces/interfaces.h"
#include "chadware2/utils/memory/vfunc/vfunc.h"
#include "chadware2/menu/skinchanger/images/skin_images.h"
#include "chadware2/features/model_preview/model_preview.h"
#include "chadware2/features/skinchanger/agent_voice_changer.h"
#include "chadware2/features/skinchanger/music_kit_changer.h"
#include "chadware2/features/skinchanger/knife_animation.h"
#include "chadware2/features/movement/bhop.h"

#include "../external/kiero/minhook/include/MinHook.h"

extern LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

ChadWare2 chadware;

bool init = false;
bool g_InitializationFailed = false;

std::atomic_bool g_Unloading = false;
std::atomic_bool g_ImGuiReady = false;
std::atomic_uint32_t g_PresentCalls = 0;
std::atomic_uint32_t g_WndProcCalls = 0;
std::recursive_mutex g_ImGuiMutex;

Present oPresent = nullptr;
ResizeBuffers oResizeBuffers = nullptr;

HWND window = nullptr;
WNDPROC oWndProc = nullptr;

ID3D11Device* pDevice = nullptr;
ID3D11DeviceContext* pContext = nullptr;
ID3D11RenderTargetView* mainRenderTargetView = nullptr;

static bool IsMouseInputMessage(UINT uMsg)
{
    switch (uMsg)
    {
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_LBUTTONDBLCLK:

    case WM_RBUTTONDOWN:
    case WM_RBUTTONUP:
    case WM_RBUTTONDBLCLK:

    case WM_MBUTTONDOWN:
    case WM_MBUTTONUP:
    case WM_MBUTTONDBLCLK:

    case WM_XBUTTONDOWN:
    case WM_XBUTTONUP:
    case WM_XBUTTONDBLCLK:

    case WM_MOUSEWHEEL:
    case WM_MOUSEHWHEEL:
    case WM_MOUSEMOVE:

    case WM_INPUT:
        return true;

    default:
        return false;
    }
}

static bool IsKeyboardInputMessage(UINT uMsg)
{
    switch (uMsg)
    {
    case WM_KEYDOWN:
    case WM_KEYUP:

    case WM_SYSKEYDOWN:
    case WM_SYSKEYUP:

    case WM_CHAR:
    case WM_SYSCHAR:
    case WM_UNICHAR:
        return true;

    default:
        return false;
    }
}

LRESULT __stdcall WndProc(const HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CallbackGuard guard(g_WndProcCalls);
    const WNDPROC originalWndProc = oWndProc;

    if (g_Unloading.load(std::memory_order_acquire))
    {
        if (originalWndProc)
            return CallWindowProc(originalWndProc, hWnd, uMsg, wParam, lParam);

        return DefWindowProc(hWnd, uMsg, wParam, lParam);
    }

    // Handle Insert before blocking input so it can still close the menu.
    if (uMsg == WM_KEYDOWN && !(lParam & (1 << 30)) && static_cast<int>(wParam) == VK_INSERT)
    {
        chadware.renderer.menu.toggleMenu();

        if (I::InputSystem)
        {
            const bool isMenuOpen = chadware.renderer.menu.showMenu;
            if (isMenuOpen)
                M::CallVFunc<int, 76U>(I::InputSystem, false);
            else if (I::EngineClient && I::EngineClient->in_game())
                M::CallVFunc<int, 76U>(I::InputSystem, true);
        }

        return 0;
    }

    if (chadware.renderer.menu.showMenu && g_ImGuiReady.load(std::memory_order_acquire))
    {
        // Give ImGui the input first so text fields, shortcuts, mouse input and
        // scrolling still work while the menu is open.
        {
            std::lock_guard<std::recursive_mutex> lock(g_ImGuiMutex);

            if (ImGui::GetCurrentContext())
                ImGui_ImplWin32_WndProcHandler(hWnd, uMsg, wParam, lParam);
        }

        // Keep mouse and keyboard input from reaching the game while the menu
        // is open. This includes WM_CHAR messages used for typing in text fields.
        if (IsMouseInputMessage(uMsg) || IsKeyboardInputMessage(uMsg))
            return 0;
    }

    if (originalWndProc)
        return CallWindowProc(originalWndProc, hWnd, uMsg, wParam, lParam);

    return DefWindowProc(hWnd, uMsg, wParam, lParam);
}

Present g_BootstrapOriginalPresent = nullptr;
void* g_BootstrapPresentTarget = nullptr;
void* g_ResizeBuffersTarget = nullptr;

std::atomic_bool g_BootstrapEnabled = false;
std::atomic_bool g_ResizeBuffersEnabled = false;
std::atomic_bool g_ShadowInstalled = false;
std::atomic_bool g_SwapChainTransition = false;
std::atomic_uint32_t g_BootstrapPresentCalls = 0;
std::atomic_uint32_t g_ResizeBuffersCalls = 0;

IDXGISwapChain* g_ShadowSwapChain = nullptr;
void** g_OriginalSwapChainVTable = nullptr;
void** g_ShadowSwapChainVTable = nullptr;
std::size_t g_ShadowSwapChainVTableSize = 0;

HRESULT __stdcall hkPresent(IDXGISwapChain* pSwapChain, UINT SyncInterval, UINT Flags);
HRESULT __stdcall hkResizeBuffers(IDXGISwapChain* pSwapChain, UINT BufferCount, UINT Width, UINT Height, DXGI_FORMAT NewFormat, UINT SwapChainFlags);
HRESULT __stdcall hkBootstrapPresentFn(IDXGISwapChain* pSwapChain, UINT SyncInterval, UINT Flags);

bool IsProcessSwapChain(IDXGISwapChain* pSwapChain)
{
    if (!pSwapChain)
        return false;

    DXGI_SWAP_CHAIN_DESC desc{};
    if (FAILED(pSwapChain->GetDesc(&desc)) || !desc.OutputWindow)
        return false;

    DWORD processId = 0;
    GetWindowThreadProcessId(desc.OutputWindow, &processId);

    return processId == GetCurrentProcessId();
}

bool IsGameWindowSwapChain(IDXGISwapChain* pSwapChain)
{
    if (!IsProcessSwapChain(pSwapChain))
        return false;

    DXGI_SWAP_CHAIN_DESC desc{};
    if (FAILED(pSwapChain->GetDesc(&desc)) || !desc.OutputWindow)
        return false;

    // Until the render window is known, accept swap chains from this process.
    // Once it is known, require the swap chain to use that window.
    return window == nullptr || desc.OutputWindow == window;
}

std::size_t GetSwapChainVTableSize(IDXGISwapChain* pSwapChain)
{
    IDXGISwapChain4* swapChain4 = nullptr;
    if (SUCCEEDED(pSwapChain->QueryInterface(__uuidof(IDXGISwapChain4), reinterpret_cast<void**>(&swapChain4))))
    {
        swapChain4->Release();

        return 41;
    }

    IDXGISwapChain3* swapChain3 = nullptr;
    if (SUCCEEDED(pSwapChain->QueryInterface(__uuidof(IDXGISwapChain3), reinterpret_cast<void**>(&swapChain3))))
    {
        swapChain3->Release();

        return 40;
    }

    IDXGISwapChain2* swapChain2 = nullptr;
    if (SUCCEEDED(pSwapChain->QueryInterface(__uuidof(IDXGISwapChain2), reinterpret_cast<void**>(&swapChain2))))
    {
        swapChain2->Release();

        return 36;
    }

    IDXGISwapChain1* swapChain1 = nullptr;
    if (SUCCEEDED(pSwapChain->QueryInterface(__uuidof(IDXGISwapChain1), reinterpret_cast<void**>(&swapChain1))))
    {
        swapChain1->Release();

        return 29;
    }

    return 18;
}

bool InstallShadowSwapChain(IDXGISwapChain* pSwapChain)
{
    if (!pSwapChain)
        return false;

    if (g_ShadowInstalled.load(std::memory_order_acquire))
        return g_ShadowSwapChain == pSwapChain;

    void** const originalVTable = *reinterpret_cast<void***>(pSwapChain);
    if (!originalVTable)
        return false;

    const std::size_t vtableSize = GetSwapChainVTableSize(pSwapChain);
    if (vtableSize <= 8)
        return false;

    void** const shadowVTable = new (std::nothrow) void*[vtableSize];
    if (!shadowVTable)
        return false;

    std::memcpy(shadowVTable, originalVTable, vtableSize * sizeof(void*));

    const Present originalPresent = reinterpret_cast<Present>(originalVTable[8]);
    if (!originalPresent)
    {
        delete[] shadowVTable;

        return false;
    }

    // ResizeBuffers uses a separate MinHook hook, so only replace Present here.
    shadowVTable[8] = reinterpret_cast<void*>(hkPresent);

    g_ShadowSwapChain = pSwapChain;
    g_OriginalSwapChainVTable = originalVTable;
    g_ShadowSwapChainVTable = shadowVTable;
    g_ShadowSwapChainVTableSize = vtableSize;
    oPresent = originalPresent;

    std::atomic_thread_fence(std::memory_order_release);

    void* const previousVTable = InterlockedCompareExchangePointer(reinterpret_cast<PVOID volatile*>(pSwapChain), shadowVTable, originalVTable);
    if (previousVTable != originalVTable)
    {
        g_ShadowSwapChain = nullptr;
        g_OriginalSwapChainVTable = nullptr;
        g_ShadowSwapChainVTable = nullptr;
        g_ShadowSwapChainVTableSize = 0;
        oPresent = nullptr;
        delete[] shadowVTable;

        return false;
    }

    // Hold a reference while the swap chain uses our table, so we can restore
    // its original table even after the game stops using the swap chain.
    pSwapChain->AddRef();
    g_ShadowInstalled.store(true, std::memory_order_release);

    return true;
}

bool RestoreShadowSwapChain()
{
    if (!g_ShadowInstalled.load(std::memory_order_acquire))
        return true;

    IDXGISwapChain* const swapChain = g_ShadowSwapChain;
    void** const originalVTable = g_OriginalSwapChainVTable;
    void** const shadowVTable = g_ShadowSwapChainVTable;

    if (!swapChain || !originalVTable || !shadowVTable)
        return false;

    void* const previousVTable = InterlockedCompareExchangePointer(reinterpret_cast<PVOID volatile*>(swapChain), originalVTable, shadowVTable);
    if (previousVTable != shadowVTable)
        return false;

    g_ShadowInstalled.store(false, std::memory_order_release);

    // Release the reference held while our table was installed.
    swapChain->Release();

    return true;
}

HRESULT CallOriginalPresent(IDXGISwapChain* pSwapChain, UINT SyncInterval, UINT Flags)
{
    const Present originalPresent = g_BootstrapEnabled.load(std::memory_order_acquire) ? g_BootstrapOriginalPresent : oPresent;
    if (!originalPresent)
        return DXGI_ERROR_INVALID_CALL;

    return originalPresent(pSwapChain, SyncInterval, Flags);
}

LRESULT CALLBACK BootstrapWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

bool GetD3D11HookTargets(void** presentTarget, void** resizeBuffersTarget)
{
    if (!presentTarget || !resizeBuffersTarget)
        return false;

    *presentTarget = nullptr;
    *resizeBuffersTarget = nullptr;

    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = BootstrapWndProc;
    wc.hInstance = instance;
    wc.lpszClassName = L"ChadWare2_D3D11_Bootstrap";

    const ATOM classAtom = RegisterClassExW(&wc);
    if (!classAtom && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        return false;

    const HWND dummyWindow = CreateWindowExW(0, wc.lpszClassName, L"", WS_OVERLAPPEDWINDOW, 0, 0, 100, 100, nullptr, nullptr, instance, nullptr);
    if (!dummyWindow)
    {
        if (classAtom)
            UnregisterClassW(wc.lpszClassName, instance);

        return false;
    }

    DXGI_SWAP_CHAIN_DESC swapChainDesc{};
    swapChainDesc.BufferCount = 2;
    swapChainDesc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    swapChainDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    swapChainDesc.OutputWindow = dummyWindow;
    swapChainDesc.SampleDesc.Count = 1;
    swapChainDesc.Windowed = TRUE;
    swapChainDesc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    const D3D_FEATURE_LEVEL featureLevels[] =
    {
        D3D_FEATURE_LEVEL_11_0,
        D3D_FEATURE_LEVEL_10_1,
        D3D_FEATURE_LEVEL_10_0
    };

    IDXGISwapChain* dummySwapChain = nullptr;
    ID3D11Device* dummyDevice = nullptr;
    ID3D11DeviceContext* dummyContext = nullptr;
    D3D_FEATURE_LEVEL selectedFeatureLevel{};

    const HRESULT hr = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
        featureLevels, ARRAYSIZE(featureLevels), D3D11_SDK_VERSION,
        &swapChainDesc, &dummySwapChain, &dummyDevice, &selectedFeatureLevel, &dummyContext);

    if (SUCCEEDED(hr) && dummySwapChain)
    {
        void** const vtable = *reinterpret_cast<void***>(dummySwapChain);
        if (vtable)
        {
            *presentTarget = vtable[8];
            *resizeBuffersTarget = vtable[13];
        }
    }

    if (dummyContext)
        dummyContext->Release();

    if (dummyDevice)
        dummyDevice->Release();

    if (dummySwapChain)
        dummySwapChain->Release();

    DestroyWindow(dummyWindow);

    if (classAtom)
        UnregisterClassW(wc.lpszClassName, instance);

    return *presentTarget != nullptr && *resizeBuffersTarget != nullptr;
}

bool InstallPresentBootstrap()
{
    if (g_BootstrapPresentTarget && g_ResizeBuffersTarget)
        return true;

    void* presentTarget = nullptr;
    void* resizeBuffersTarget = nullptr;

    if (!GetD3D11HookTargets(&presentTarget, &resizeBuffersTarget))
        return false;

    MH_STATUS status = MH_Initialize();
    if (status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED)
        return false;

    status = MH_CreateHook(presentTarget, reinterpret_cast<void*>(hkBootstrapPresentFn), reinterpret_cast<void**>(&g_BootstrapOriginalPresent));
    if (status != MH_OK)
        return false;

    status = MH_CreateHook(resizeBuffersTarget, reinterpret_cast<void*>(hkResizeBuffers), reinterpret_cast<void**>(&oResizeBuffers));
    if (status != MH_OK)
    {
        MH_RemoveHook(presentTarget);
        g_BootstrapOriginalPresent = nullptr;

        return false;
    }

    g_BootstrapPresentTarget = presentTarget;
    g_ResizeBuffersTarget = resizeBuffersTarget;

    status = MH_EnableHook(resizeBuffersTarget);
    if (status != MH_OK && status != MH_ERROR_ENABLED)
    {
        MH_RemoveHook(resizeBuffersTarget);
        MH_RemoveHook(presentTarget);
        g_BootstrapPresentTarget = nullptr;
        g_ResizeBuffersTarget = nullptr;
        g_BootstrapOriginalPresent = nullptr;
        oResizeBuffers = nullptr;

        return false;
    }

    g_ResizeBuffersEnabled.store(true, std::memory_order_release);

    status = MH_EnableHook(presentTarget);
    if (status != MH_OK && status != MH_ERROR_ENABLED)
    {
        MH_DisableHook(resizeBuffersTarget);
        g_ResizeBuffersEnabled.store(false, std::memory_order_release);
        MH_RemoveHook(resizeBuffersTarget);
        MH_RemoveHook(presentTarget);
        g_BootstrapPresentTarget = nullptr;
        g_ResizeBuffersTarget = nullptr;
        g_BootstrapOriginalPresent = nullptr;
        oResizeBuffers = nullptr;

        return false;
    }
    Bhop::Initialize();
    InventorySync::Initialize();
    g_BootstrapEnabled.store(true, std::memory_order_release);

    return true;
}

bool DisablePresentBootstrap()
{
    if (!g_BootstrapPresentTarget || !g_BootstrapEnabled.load(std::memory_order_acquire))
        return true;

    const MH_STATUS status = MH_DisableHook(g_BootstrapPresentTarget);
    if (status != MH_OK && status != MH_ERROR_DISABLED)
        return false;

    g_BootstrapEnabled.store(false, std::memory_order_release);

    return true;
}

bool DisableResizeBuffersHook()
{
    if (!g_ResizeBuffersTarget || !g_ResizeBuffersEnabled.load(std::memory_order_acquire))
        return true;

    const MH_STATUS status = MH_DisableHook(g_ResizeBuffersTarget);
    if (status != MH_OK && status != MH_ERROR_DISABLED)
        return false;

    g_ResizeBuffersEnabled.store(false, std::memory_order_release);

    return true;
}

void CleanupRenderTarget()
{
    if (mainRenderTargetView)
    {
        mainRenderTargetView->Release();
        mainRenderTargetView = nullptr;
    }
}

bool CreateRenderTarget(IDXGISwapChain* pSwapChain)
{
    if (!pSwapChain || !pDevice)
        return false;

    ID3D11Texture2D* backBuffer = nullptr;
    HRESULT hr = pSwapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&backBuffer));

    if (FAILED(hr))
        return false;

    hr = pDevice->CreateRenderTargetView(backBuffer, nullptr, &mainRenderTargetView);
    backBuffer->Release();

    return SUCCEEDED(hr);
}

HRESULT __stdcall hkBootstrapPresentFn(IDXGISwapChain* pSwapChain, UINT SyncInterval, UINT Flags)
{
    CallbackGuard guard(g_BootstrapPresentCalls);

    if (!g_Unloading.load(std::memory_order_acquire) && IsProcessSwapChain(pSwapChain) && !g_ShadowInstalled.load(std::memory_order_acquire))
        InstallShadowSwapChain(pSwapChain);

    if (!g_BootstrapOriginalPresent)
        return DXGI_ERROR_INVALID_CALL;

    return g_BootstrapOriginalPresent(pSwapChain, SyncInterval, Flags);
}

extern "C" void* __guard_check_icall_fptr;
extern "C" void* __guard_dispatch_icall_fptr;
extern "C" void* __guard_xfg_check_icall_fptr;
extern "C" void* __guard_xfg_dispatch_icall_fptr;

extern "C" decltype(&D3DCompile) __imp_D3DCompile;

HRESULT __stdcall hkPresent(IDXGISwapChain* pSwapChain, UINT SyncInterval, UINT Flags)
{
    CallbackGuard guard(g_PresentCalls);

    if (g_Unloading.load(std::memory_order_acquire))
        return CallOriginalPresent(pSwapChain, SyncInterval, Flags);

    if (g_SwapChainTransition.load(std::memory_order_acquire))
        return CallOriginalPresent(pSwapChain, SyncInterval, Flags);

    if (g_InitializationFailed)
        return CallOriginalPresent(pSwapChain, SyncInterval, Flags);

    if (!init)
    {
        if (FAILED(pSwapChain->GetDevice(__uuidof(ID3D11Device), reinterpret_cast<void**>(&pDevice))))
            return CallOriginalPresent(pSwapChain, SyncInterval, Flags);

        pDevice->GetImmediateContext(&pContext);

        DXGI_SWAP_CHAIN_DESC sd{};
        pSwapChain->GetDesc(&sd);
        window = sd.OutputWindow;

        if (!CreateRenderTarget(pSwapChain))
        {
            if (pContext)
            {
                pContext->Release();
                pContext = nullptr;
            }

            if (pDevice)
            {
                pDevice->Release();
                pDevice = nullptr;
            }

            return CallOriginalPresent(pSwapChain, SyncInterval, Flags);
        }

        if (!chadware.init(window, pDevice, pContext, mainRenderTargetView))
        {
            g_InitializationFailed = true;
            CleanupRenderTarget();

            if (pContext)
            {
                pContext->Release();
                pContext = nullptr;
            }

            pDevice->Release();
            pDevice = nullptr;

            return CallOriginalPresent(pSwapChain, SyncInterval, Flags);
        }

        oWndProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(WndProc)));
        g_ImGuiReady.store(true, std::memory_order_release);
        init = true;
    }

    if (!mainRenderTargetView && !CreateRenderTarget(pSwapChain))
        return CallOriginalPresent(pSwapChain, SyncInterval, Flags);

    {
        std::lock_guard<std::recursive_mutex> lock(g_ImGuiMutex);

        if (g_ImGuiReady.load(std::memory_order_acquire) && ImGui::GetCurrentContext())
        {
            ImGui_ImplDX11_NewFrame();
            ImGui_ImplWin32_NewFrame();
            ImGui::NewFrame();

            // Prepare the preview textures before the menu creates draw commands
            // that use them. Only Direct3D work belongs here. Panorama scripts
            // must not run from Present.
            ModelPreview::TickRenderThread();
            SkinImages::UploadMusicKitImages();

            chadware.renderer.menu.render();
            ImGui::Render();

            if (mainRenderTargetView && pContext)
            {
                pContext->OMSetRenderTargets(1, &mainRenderTargetView, nullptr);
                ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
            }
        }
    }

    return CallOriginalPresent(pSwapChain, SyncInterval, Flags);
}

HRESULT __stdcall hkResizeBuffers(IDXGISwapChain* pSwapChain, UINT BufferCount, UINT Width, UINT Height, DXGI_FORMAT NewFormat, UINT SwapChainFlags)
{
    CallbackGuard guard(g_ResizeBuffersCalls);

    if (!oResizeBuffers)
        return DXGI_ERROR_INVALID_CALL;

    if (g_Unloading.load(std::memory_order_acquire))
        return oResizeBuffers(pSwapChain, BufferCount, Width, Height, NewFormat, SwapChainFlags);

    if (!IsGameWindowSwapChain(pSwapChain))
        return oResizeBuffers(pSwapChain, BufferCount, Width, Height, NewFormat, SwapChainFlags);

    const bool currentSwapChain = pSwapChain == g_ShadowSwapChain;
    g_SwapChainTransition.store(true, std::memory_order_release);

    // If the same window now uses a different swap chain, move the Present hook
    // to that swap chain before rendering resumes.
    if (!currentSwapChain && g_ShadowInstalled.load(std::memory_order_acquire))
    {
        CleanupRenderTarget();

        // The reference held by InstallShadowSwapChain keeps the old swap chain
        // alive while we restore its original table.
        if (!RestoreShadowSwapChain())
        {
            g_SwapChainTransition.store(false, std::memory_order_release);

            return oResizeBuffers(pSwapChain, BufferCount, Width, Height, NewFormat, SwapChainFlags);
        }

        // Another thread could still be using the old table for a Present call.
        // Leave it allocated until the process exits.
        g_ShadowSwapChain = nullptr;
        g_OriginalSwapChainVTable = nullptr;
        g_ShadowSwapChainVTable = nullptr;
        g_ShadowSwapChainVTableSize = 0;
        oPresent = nullptr;

        if (!InstallShadowSwapChain(pSwapChain))
        {
            g_SwapChainTransition.store(false, std::memory_order_release);

            return oResizeBuffers(pSwapChain, BufferCount, Width, Height, NewFormat, SwapChainFlags);
        }
    }
    else
        CleanupRenderTarget();

    const HRESULT hr = oResizeBuffers(pSwapChain, BufferCount, Width, Height, NewFormat, SwapChainFlags);
    if (SUCCEEDED(hr) && pSwapChain == g_ShadowSwapChain)
        CreateRenderTarget(pSwapChain);

    g_SwapChainTransition.store(false, std::memory_order_release);

    return hr;
}



DWORD WINAPI MainThread(LPVOID lpReserved)
{
    {
        bool bootstrapInstalled = false;
        SkinImages::MusicImagePreparation preparation;

        while (!GetAsyncKeyState(VK_NEXT))
        {
            if (!bootstrapInstalled)
                bootstrapInstalled = InstallPresentBootstrap();

            if (bootstrapInstalled && g_ShadowInstalled.load(std::memory_order_acquire) && g_BootstrapEnabled.load(std::memory_order_acquire))
                DisablePresentBootstrap();

            AgentVoice::Prepare();
            SkinImages::PrepareMusicKitImages(preparation);
            Sleep(10);
        }
    }

    KnifeAnimation::Shutdown();
    AgentVoice::Shutdown();

    MusicKitChanger::BeginShutdown();

    for (int i = 0; i < 200 && !MusicKitChanger::IsRestored(); ++i)
        Sleep(10);

    MusicKitChanger::Shutdown();
    SkinImages::StopMusicKitPreparation();

    if (I::InputSystem && chadware.renderer.menu.showMenu)
    {
        chadware.renderer.menu.showMenu = false;

        if (I::EngineClient && I::EngineClient->in_game())
            M::CallVFunc<int, 76U>(I::InputSystem, true);
    }

    g_Unloading.store(true, std::memory_order_release);
    g_ImGuiReady.store(false, std::memory_order_release);

    DisablePresentBootstrap();
    DisableResizeBuffersHook();
    RestoreShadowSwapChain();

    if (window != nullptr && oWndProc != nullptr)
    {
        const WNDPROC currentWndProc = reinterpret_cast<WNDPROC>(GetWindowLongPtrW(window, GWLP_WNDPROC));
        if (currentWndProc == WndProc)
            SetWindowLongPtrW(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(oWndProc));
    }

    H::Hooks hookManager;
    hookManager.shutdown();

    int stableZeroCount = 0;
    while (stableZeroCount < 100)
    {
        const std::uint32_t bootstrapCalls = g_BootstrapPresentCalls.load(std::memory_order_acquire);
        const std::uint32_t presentCalls = g_PresentCalls.load(std::memory_order_acquire);
        const std::uint32_t resizeCalls = g_ResizeBuffersCalls.load(std::memory_order_acquire);
        const std::uint32_t wndProcCalls = g_WndProcCalls.load(std::memory_order_acquire);
        const std::uint32_t featureCalls = H::ActiveCallbacks.load(std::memory_order_acquire);

        if (bootstrapCalls == 0 && presentCalls == 0 && resizeCalls == 0 && wndProcCalls == 0 && featureCalls == 0)
            ++stableZeroCount;
        else
            stableZeroCount = 0;

        Sleep(1);
    }

    ModelPreview::Shutdown();
    SkinImages::Shutdown();

    const MH_STATUS minHookShutdown = MH_Uninitialize();
    (void)minHookShutdown;

    if (init)
    {
        ImGui_ImplDX11_Shutdown();
        ImGui_ImplWin32_Shutdown();

        if (ImGui::GetCurrentContext() != nullptr)
            ImGui::DestroyContext();

        init = false;
    }

    CleanupRenderTarget();

    if (pContext)
    {
        pContext->Release();
        pContext = nullptr;
    }

    if (pDevice)
    {
        pDevice->Release();
        pDevice = nullptr;
    }

    oWndProc = nullptr;
    window = nullptr;

    if (g_ShadowSwapChainVTable)
    {
        delete[] g_ShadowSwapChainVTable;
        g_ShadowSwapChainVTable = nullptr;
    }

    g_ShadowSwapChain = nullptr;
    g_OriginalSwapChainVTable = nullptr;
    g_ShadowSwapChainVTableSize = 0;
    oPresent = nullptr;
    oResizeBuffers = nullptr;
    g_ResizeBuffersTarget = nullptr;

    Sleep(10);

    FreeLibraryAndExitThread(reinterpret_cast<HMODULE>(lpReserved), EXIT_SUCCESS);
    Bhop::Shutdown();
    return 0;
}

BOOL WINAPI DllMain(HMODULE hMod, DWORD dwReason, LPVOID lpReserved)
{
    if (dwReason == DLL_PROCESS_ATTACH)
    {
        DisableThreadLibraryCalls(hMod);

        const HANDLE thread = CreateThread(nullptr, 0, MainThread, hMod, 0, nullptr);
        if (thread)
            CloseHandle(thread);
    }

    return TRUE;
}
