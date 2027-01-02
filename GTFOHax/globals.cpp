#include "globals.h"
#include <chrono>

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
    std::mutex worldSecurityDoorMtx;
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
    bool unlockLevels = false;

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
    ImFont* scalableFont;
    ImFont* popupFont;
    ImFont* espFont;
    bool chineseFontAvailable = false;

    struct QueuedAction
    {
        std::function<void()> run;
        std::chrono::steady_clock::time_point queued;
    };
    static std::mutex queuedActionsMtx;
    static std::vector<QueuedAction> queuedActions;

    void RunOnMainThread(std::function<void()> action)
    {
        std::lock_guard<std::mutex> lock(queuedActionsMtx);
        queuedActions.push_back({ std::move(action), std::chrono::steady_clock::now() });
    }

    void RunQueuedActions()
    {
        std::vector<QueuedAction> actions;
        {
            std::lock_guard<std::mutex> lock(queuedActionsMtx);
            actions.swap(queuedActions);
        }
        // This only gets called while there is a player, so what was clicked in the lobby would happen after the drop
        const auto now = std::chrono::steady_clock::now();
        for (const QueuedAction& action : actions)
            if (now - action.queued < std::chrono::seconds(1))
                action.run();
    }
}