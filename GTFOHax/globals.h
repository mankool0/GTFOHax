#pragma once
#include "pch-il2cpp.h"
#include <windows.h>
#include <d3d11.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include "kiero.h"
#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_dx12.h"
#include <atomic>
#include <vector>
#include <functional>
#include <string>
#include <memory>
#include <thread>
#include "InputUtil.h"
#include <mutex>
#include <shared_mutex>


typedef HRESULT(__stdcall* Present) (IDXGISwapChain* pSwapChain, UINT SyncInterval, UINT Flags);
typedef HRESULT(__stdcall* Present1) (IDXGISwapChain1* pSwapChain, UINT SyncInterval, UINT PresentFlags, const DXGI_PRESENT_PARAMETERS* pPresentParameters);
typedef HRESULT(__stdcall* ResizeBuffers) (IDXGISwapChain* pSwapChain, UINT BufferCount, UINT Width, UINT Height, DXGI_FORMAT NewFormat, UINT SwapChainFlags);
typedef void(__stdcall* ExecuteCommandLists) (ID3D12CommandQueue* pQueue, UINT NumCommandLists, ID3D12CommandList* const* ppCommandLists);
typedef BOOL(WINAPI* hSetCursorPos) (int X, int Y);

namespace G {
    extern bool running;
    extern HMODULE hModule;
    extern HANDLE runThread;
    extern Present oPresent;
    extern ID3D11Device* pDevice;
    extern ID3D11DeviceContext* pContext;
    extern ID3D11RenderTargetView* mainRenderTargetView;
    extern std::atomic<WNDPROC> oWndProc;
    extern HWND windowHwnd;
    extern hSetCursorPos oSetCursorPos;

    extern std::string configPath;

    extern std::mutex worldItemsMtx;
    extern std::mutex worldArtifMtx;
    extern std::mutex worldCarryMtx;
    extern std::mutex worldKeyMtx;
    extern std::mutex worldGenericMtx;
    extern std::mutex worldResourcePackMtx;
    extern std::mutex worldTerminalsMtx;
    extern std::mutex worldHSUMtx;
    extern std::mutex worldBulkheadMtx;
    extern std::mutex worldSecurityDoorMtx;
    extern std::mutex imguiMtx;
    extern std::mutex enemyAimMtx;

    // Held shared by RenderESP and the enemy refresh thread while they read level objects (only if inLevel),
    // and exclusively to clear inLevel. See hkGameStateManager_ChangeState.
    extern std::shared_mutex levelMtx;

    extern std::atomic<bool> initialized;
    extern bool showMenu;
    extern bool gameQuit;
    extern KeyBind menuKey;
    extern KeyBind unloadKey;

    extern bool watermark;
    extern int watermarkCorner;
    extern bool unlockLevels;

    extern app::Camera* mainCamera;
    extern app::Matrix4x4 w2CamMatrix;
    extern app::Matrix4x4 projMatrix;
    extern app::Matrix4x4 viewMatrix;
    extern app::Matrix4x4 renderViewMatrix;
    extern app::PlayerAgent* localPlayer;
    extern bool inLevel;
    extern float cameraFov;
    extern float cameraAspect;
    // The resolution of the game. The window can be larger, so don't draw with it.
    extern int32_t screenHeight;
    extern int32_t screenWidth;
    // Where the picture of the game is in the window, for drawing. Only valid while the ESP is drawn.
    extern ImVec2 viewPos;
    extern ImVec2 viewSize;

    extern ImFont* defaultFont;
    extern ImFont* scalableFont; // the menu's when it isn't shown at the normal size
    extern ImFont* popupFont; // also for the watermark and the messages over the game
    extern ImFont* espFont;
    extern bool chineseFontAvailable;

    // For what the menu and the hotkeys do in the game: they run on the render thread, and the game's objects may
    // only be changed on its main thread. Dropped if there is no player within a second.
    void RunOnMainThread(std::function<void()> action);
    void RunQueuedActions();
}
