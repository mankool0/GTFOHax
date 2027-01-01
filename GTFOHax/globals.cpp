#include "globals.h"

namespace G {
    bool running = true;
    HMODULE hModule;
    HANDLE runThread;
    Present oPresent = NULL;
    ID3D11Device* pDevice = NULL;
    ID3D11DeviceContext* pContext = NULL;
    ID3D11RenderTargetView* mainRenderTargetView = NULL;
    std::atomic<WNDPROC> oWndProc{ NULL };
    HWND windowHwnd = NULL;
    hSetCursorPos oSetCursorPos = NULL;

    std::string configPath = "GTFOHax.json";

    std::mutex worldItemsMtx;
    std::mutex worldArtifMtx;
    std::mutex worldCarryMtx;
    std::mutex worldKeyMtx;
    std::mutex worldGenericMtx;
    std::mutex worldResourcePackMtx;
    std::mutex worldTerminalsMtx;
    std::mutex worldHSUMtx;
    std::mutex worldBulkheadMtx;
    std::mutex imguiMtx;
    std::mutex enemyAimMtx;
    std::shared_mutex levelMtx;

    std::atomic<bool> initialized{ false };
    bool showMenu = true;
    bool gameQuit = false;
    KeyBind menuKey(KeyBind::INSERT);
    KeyBind unloadKey(KeyBind::DEL);

    bool watermark = true;
    int watermarkCorner = 0;

    app::Camera* mainCamera = NULL;
    app::Matrix4x4 w2CamMatrix;
    app::Matrix4x4 projMatrix;
    app::Matrix4x4 viewMatrix;
    app::Matrix4x4 renderViewMatrix;
    app::PlayerAgent* localPlayer = nullptr;
    bool inLevel = false;
    float cameraFov = 70.0f;
    float cameraAspect = 16.0f / 9.0f;
    int32_t screenHeight = 0;
    int32_t screenWidth = 0;
    ImVec2 viewPos;
    ImVec2 viewSize;

    ImFont* defaultFont;
    ImFont* espFont;
    bool chineseFontAvailable = false;

    std::queue<std::function<void()>> callbacks;
}