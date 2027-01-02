#include "hooks.h"
#include "menu.h"
#include "menu_style.h"
#include "ui.h"
#include "hacks/player.h"
#include "framework/helpers.h"
#include "hacks/esp.h"
#include "hacks/esp_render.h"
#include "fonts/fonts.h"
#include "hacks/enemy.h"
#include "hacks/loading.h"
#include "hacks/fullbright.h"
#include "hacks/codes.h"

#include <utility>
#include <vector>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <map>
#include <string>
#include <misc/freetype/imgui_freetype.h>
#include "utils/math.h"
#include "hacks/aimbot.h"
#include "i18n/i18n.h"
#include "config/config.h"

#include "MinHook.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

LRESULT __stdcall WndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

bool hookFailed = false;
static bool g_hooksEnabled = false; // set once InitHooks has enabled everything it created
std::map<std::string, LPVOID> hooks;
std::vector<std::pair<LPVOID, std::string>> hookTargets;

std::string HookErrorToString(LONG code)
{
    switch (code)
    {
    case MH_UNKNOWN:
        return "MH_UNKNOWN";
    case MH_OK:
        return "MH_OK";
    case MH_ERROR_ALREADY_INITIALIZED:
        return "MH_ERROR_ALREADY_INITIALIZED";
    case MH_ERROR_NOT_INITIALIZED:
        return "MH_ERROR_NOT_INITIALIZED";
    case MH_ERROR_ALREADY_CREATED:
        return "MH_ERROR_ALREADY_CREATED";
    case MH_ERROR_NOT_CREATED:
        return "MH_ERROR_NOT_CREATED";
    case MH_ERROR_ENABLED:
        return "MH_ERROR_ENABLED";
    case MH_ERROR_DISABLED:
        return "MH_ERROR_DISABLED";
    case MH_ERROR_NOT_EXECUTABLE:
        return "MH_ERROR_NOT_EXECUTABLE";
    case MH_ERROR_UNSUPPORTED_FUNCTION:
        return "MH_ERROR_UNSUPPORTED_FUNCTION";
    case MH_ERROR_MEMORY_ALLOC:
        return "MH_ERROR_MEMORY_ALLOC";
    case MH_ERROR_MEMORY_PROTECT:
        return "MH_ERROR_MEMORY_PROTECT";
    case MH_ERROR_MODULE_NOT_FOUND:
        return "MH_ERROR_MODULE_NOT_FOUND";
    case MH_ERROR_FUNCTION_NOT_FOUND:
        return "MH_ERROR_FUNCTION_NOT_FOUND";
    default:
        return std::to_string(code);
    }
}

#if defined(_M_X64) || defined(__x86_64__)
// MinHook's x64 trampoline relocates a leading RIP-relative `jmp qword ptr [rip + disp32]`
// (FF 25 <disp32>, commonly written by BepInEx/Il2CppInterop/Dobby) by truncating
// `(pOldSlot - pNewRip)` to UINT32 without checking for signed 32-bit overflow.
// When an existing detour places its jump-table slot near -2GB and MinHook allocates its
// trampoline on the opposite side of the target, the >2GB delta wraps by 4GB and causes an
// immediate access violation on the first call through the trampoline. Detect this overflow
// and route the original pointer through a 19-byte register-preserving 64-bit indirect stub.
static std::mutex            g_indirectJmpStubMtx;
static std::vector<uint8_t*> g_indirectJmpStubPages;
static size_t                g_indirectJmpStubUsed = 0;
static constexpr size_t      kIndirectJmpStubPageSize = 4096;
static constexpr size_t      kIndirectJmpStubStride   = 32;

static bool TryReadLeadingRipIndirectJmpSlot(PVOID target, uintptr_t& outSlotAddr, size_t& outInstLen)
{
    if (!target)
        return false;

    MEMORY_BASIC_INFORMATION mbi{};
    if (!VirtualQuery(target, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT
        || mbi.Protect == PAGE_NOACCESS || (mbi.Protect & PAGE_GUARD))
        return false;

    const uint8_t* bytes = reinterpret_cast<const uint8_t*>(target);
    size_t dispOffset = 0;
    size_t instLen = 0;
    if (bytes[0] == 0xFF && bytes[1] == 0x25)
    {
        dispOffset = 2;
        instLen = 6;
    }
    else if (bytes[0] == 0x48 && bytes[1] == 0xFF && bytes[2] == 0x25)
    {
        dispOffset = 3;
        instLen = 7;
    }
    else
    {
        return false;
    }

    int32_t disp = 0;
    std::memcpy(&disp, bytes + dispOffset, sizeof(disp));
    outSlotAddr = reinterpret_cast<uintptr_t>(target) + instLen + static_cast<intptr_t>(disp);
    outInstLen = instLen;
    return true;
}

static PVOID AllocateIndirectJmpStub(uintptr_t slotAddr)
{
    std::lock_guard<std::mutex> lock(g_indirectJmpStubMtx);
    if (g_indirectJmpStubPages.empty() || g_indirectJmpStubUsed + kIndirectJmpStubStride > kIndirectJmpStubPageSize)
    {
        uint8_t* page = reinterpret_cast<uint8_t*>(
            VirtualAlloc(nullptr, kIndirectJmpStubPageSize, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
        if (!page)
            return nullptr;
        g_indirectJmpStubPages.push_back(page);
        g_indirectJmpStubUsed = 0;
    }

    uint8_t* stub = g_indirectJmpStubPages.back() + g_indirectJmpStubUsed;
    g_indirectJmpStubUsed += kIndirectJmpStubStride;

    // push rax; movabs rax, slotAddr; mov rax, [rax]; xchg [rsp], rax; ret
    stub[0]  = 0x50;
    stub[1]  = 0x48;
    stub[2]  = 0xB8;
    std::memcpy(stub + 3, &slotAddr, sizeof(uint64_t));
    stub[11] = 0x48;
    stub[12] = 0x8B;
    stub[13] = 0x00;
    stub[14] = 0x48;
    stub[15] = 0x87;
    stub[16] = 0x04;
    stub[17] = 0x24;
    stub[18] = 0xC3;

    FlushInstructionCache(GetCurrentProcess(), stub, 19);
    return stub;
}

static void FreeIndirectJmpStubPages()
{
    std::lock_guard<std::mutex> lock(g_indirectJmpStubMtx);
    for (uint8_t* page : g_indirectJmpStubPages)
    {
        if (page)
            VirtualFree(page, 0, MEM_RELEASE);
    }
    g_indirectJmpStubPages.clear();
    g_indirectJmpStubUsed = 0;
}
#endif

// Only creates the hook while InitHooks is running, which enables them all together at the end. Until then
// no other thread runs our code, so what it uses can be set up without locks.
void HookAttach(PVOID ppPointer, PVOID pDetour, PVOID* fpOrig, std::string functionName)
{
#if defined(_M_X64) || defined(__x86_64__)
    uintptr_t leadingSlotAddr = 0;
    size_t leadingInstLen = 0;
    const bool hasLeadingRipIndirectJmp = TryReadLeadingRipIndirectJmpSlot(ppPointer, leadingSlotAddr, leadingInstLen);
#endif

    MH_STATUS codeCreate, codeEnable = MH_OK;
    codeCreate = MH_CreateHook(ppPointer, pDetour, fpOrig);
    if (codeCreate == MH_OK)
    {
#if defined(_M_X64) || defined(__x86_64__)
        if (hasLeadingRipIndirectJmp && fpOrig && *fpOrig)
        {
            const uintptr_t trampAddr = reinterpret_cast<uintptr_t>(*fpOrig);
            const int64_t rel = static_cast<int64_t>(leadingSlotAddr) - static_cast<int64_t>(trampAddr + leadingInstLen);
            if (rel < INT32_MIN || rel > INT32_MAX)
            {
                if (PVOID safeStub = AllocateIndirectJmpStub(leadingSlotAddr))
                {
                    *fpOrig = safeStub;
                    il2cppi_log_write("Applied 64-bit indirect-jump trampoline fix on: " + functionName);
                }
            }
        }
#endif
        hookTargets.push_back({ppPointer, functionName});
        if (g_hooksEnabled)
            codeEnable = MH_EnableHook(ppPointer);
    }

    if (codeCreate != MH_OK || codeEnable != MH_OK)
    {
        std::string error = "HookAttach Failed On: " + functionName + " With Create: " + HookErrorToString(codeCreate) + " Enable: " + HookErrorToString(codeEnable);
        il2cppi_log_write(error);
        hookFailed = true;
    }
}

void HookDetach(PVOID ppPointer, std::string functionName)
{
    MH_STATUS code = MH_RemoveHook(ppPointer);
    if (code != MH_OK)
    {
        std::string error = "HookDetach Failed On: " + functionName + "With " + HookErrorToString(code);
        il2cppi_log_write(error);
    }
}

static float s_pendingBulletDamage = 0.0f;

// Active only while the local player's own held BulletWeapon/Shotgun is inside Fire().
// Weapon_CastWeaponRay_1 is shared globally by sentry guns (on Master/Client), synced
// teammate/bot weapons, and the glue gun, so gating on this prevents hijacking them.
// Tracks per-shot / per-pellet state so piercing continuation rays pass through untouched
// instead of bending 180 degrees back or re-teleporting onto the same enemy collider.
struct LocalWeaponFireState
{
    bool active = false;
    bool isShotgun = false;
    app::BulletWeapon* weapon = nullptr;
    uint32_t initialDamageSearchID = 0;
    float initialMaxRayDist = 0.0f;
    bool hasFirstOrigin = false;
    app::Vector3 firstOriginPos = { 0.0f, 0.0f, 0.0f };
    uint32_t rayCallCount = 0;
    bool hasRedirectedSearchID = false;
    uint32_t lastRedirectedSearchID = 0;
    bool recordedVisuals = false;

    // Per-shot Magic Bullet probe cache so multi-pellet shotguns aiming at the same still-live
    // limb avoid repeating up to 11 Physics_Raycast probes for every pellet.
    bool hasCachedMagic = false;
    app::Dam_EnemyDamageLimb* cachedMagicLimb = nullptr;
    int32_t cachedMagicColliderId = 0;
    int32_t cachedMagicMask = 0;
    Aimbot::MagicBulletShot cachedMagicShot;
};

static thread_local LocalWeaponFireState s_localFire;

struct ScopedLocalWeaponFire
{
    LocalWeaponFireState prev;
    ScopedLocalWeaponFire(bool isLocal, bool isShotgun, app::BulletWeapon* weapon)
        : prev(s_localFire)
    {
        s_localFire = LocalWeaponFireState{};
        if (isLocal && weapon != nullptr)
        {
            s_localFire.active = true;
            s_localFire.isShotgun = isShotgun;
            s_localFire.weapon = weapon;
            s_localFire.initialDamageSearchID = weapon->fields.m_damageSearchID;
            s_localFire.initialMaxRayDist = weapon->fields._.MaxRayDist;
        }
    }
    ~ScopedLocalWeaponFire() { s_localFire = prev; }
};

struct ScopedBoolFlag
{
    bool& flag;
    bool prev;
    ScopedBoolFlag(bool& f, bool value) : flag(f), prev(f) { flag = value; }
    ~ScopedBoolFlag() { flag = prev; }
};

// Solo/Auto Scan cache each scanner's original value so we can restore it when the toggle goes
// off. File scope (not a function static) because hkGameStateManager_ChangeState also clears them.
static std::map<app::CP_PlayerScanner*, int>   g_origScanReq;        // Solo Scan: original m_playerRequirement
static std::map<app::CP_PlayerScanner*, float> g_origScanRadiusSqr;  // Auto Scan: original m_scanRadiusSqr

// For what has to be undone when it's turned off: unloading the mod turns it off too. Run() waits for that.
static bool IsActive(const KeyBindToggle& toggle)
{
    return G::running && toggle.isToggled();
}

// Dual D3D11 / D3D12 rendering backend state (supports vanilla D3D11 and DX12 present bridges
// such as ForgeFrameGen with DLSS / AMD FSR Frame Generation).
enum class RenderBackend
{
    None = 0,
    D3D11,
    D3D12,
};

struct Dx12SrvAllocator
{
    ID3D12DescriptorHeap*       heap = nullptr;
    D3D12_CPU_DESCRIPTOR_HANDLE cpuStart{};
    D3D12_GPU_DESCRIPTOR_HANDLE gpuStart{};
    UINT                        increment = 0;
    UINT                        capacity = 0;
    std::vector<UINT>           freeIndices;
    std::mutex                  mtx;

    bool Create(ID3D12Device* device, UINT cap = 64)
    {
        Destroy();
        D3D12_DESCRIPTOR_HEAP_DESC desc{};
        desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        desc.NumDescriptors = cap;
        desc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        if (FAILED(device->CreateDescriptorHeap(&desc, IID_PPV_ARGS(&heap))) || !heap)
            return false;

        cpuStart = heap->GetCPUDescriptorHandleForHeapStart();
        gpuStart = heap->GetGPUDescriptorHandleForHeapStart();
        increment = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        capacity = cap;
        freeIndices.clear();
        freeIndices.reserve(cap);
        for (UINT i = cap; i > 0; --i)
            freeIndices.push_back(i - 1);
        return true;
    }

    void Destroy()
    {
        std::lock_guard<std::mutex> lock(mtx);
        if (heap)
        {
            heap->Release();
            heap = nullptr;
        }
        freeIndices.clear();
        capacity = 0;
        increment = 0;
    }

    void Alloc(D3D12_CPU_DESCRIPTOR_HANDLE* outCpu, D3D12_GPU_DESCRIPTOR_HANDLE* outGpu)
    {
        std::lock_guard<std::mutex> lock(mtx);
        if (freeIndices.empty())
        {
            outCpu->ptr = 0;
            outGpu->ptr = 0;
            return;
        }
        UINT idx = freeIndices.back();
        freeIndices.pop_back();
        outCpu->ptr = cpuStart.ptr + static_cast<SIZE_T>(idx) * increment;
        outGpu->ptr = gpuStart.ptr + static_cast<UINT64>(idx) * increment;
    }

    void Free(D3D12_CPU_DESCRIPTOR_HANDLE cpu, D3D12_GPU_DESCRIPTOR_HANDLE)
    {
        std::lock_guard<std::mutex> lock(mtx);
        if (!heap || increment == 0 || cpu.ptr < cpuStart.ptr)
            return;
        UINT idx = static_cast<UINT>((cpu.ptr - cpuStart.ptr) / increment);
        if (idx < capacity)
            freeIndices.push_back(idx);
    }
};

struct Dx12BackBuffer
{
    ID3D12Resource*             resource = nullptr;
    D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle{};
};

struct Dx12FrameContext
{
    ID3D12CommandAllocator* cmdAllocator = nullptr;
    UINT64                  fenceValue = 0; // reached once the GPU is done with this slot's last overlay
};

// How many overlays can be queued on the GPU before we have to wait for the oldest one. ImGui cycles through
// this many vertex/index buffers, so g_dx12Frames has to be this long and advance whenever ImGui does. It has
// nothing to do with the back buffers: their number can change on resize, and we don't draw on every present.
static constexpr UINT  kDx12FramesInFlight = 4;
static constexpr DWORD kDx12FrameTimeoutMs = 200;
static constexpr DWORD kDx12IdleTimeoutMs = 2000;

static std::mutex                  g_renderMtx;
static RenderBackend               g_renderBackend = RenderBackend::None;
static IDXGISwapChain*             g_activeSwapChain = nullptr;
static Present1                    g_oPresent1 = nullptr;
static ResizeBuffers               g_oResizeBuffers = nullptr;
static Present                     g_oDx12Present = nullptr;
static Present1                    g_oDx12Present1 = nullptr;
static ResizeBuffers               g_oDx12ResizeBuffers = nullptr;
static ExecuteCommandLists         g_oExecuteCommandLists = nullptr;
static bool                        g_dx12ExecHooked = false;

static std::mutex                  g_dx12QueueMtx;
static ID3D12Device*               g_dx12TargetDevice = nullptr;
static ID3D12CommandQueue*         g_dx12CapturedQueue = nullptr;

static ID3D12Device*               g_dx12Device = nullptr;
static ID3D12CommandQueue*         g_dx12CommandQueue = nullptr;
static ID3D12DescriptorHeap*       g_dx12RtvHeap = nullptr;
static Dx12SrvAllocator            g_dx12SrvAlloc;
static ID3D12GraphicsCommandList*  g_dx12CmdList = nullptr;
static ID3D12Fence*                g_dx12Fence = nullptr;
static HANDLE                      g_dx12FenceEvent = nullptr;
static UINT64                      g_dx12FenceValue = 0;
static Dx12FrameContext            g_dx12Frames[kDx12FramesInFlight];
static UINT                        g_dx12FrameIndex = 0;
static std::vector<Dx12BackBuffer> g_dx12BackBuffers;
static DXGI_FORMAT                 g_dx12RtvFormat = DXGI_FORMAT_UNKNOWN;
static bool                        g_dx12BackBuffersReady = false;

static thread_local bool           s_inPresent = false;
// The DIRECT queue this thread last used since we drew. Not a reference, only valid during the Present that follows
static thread_local ID3D12CommandQueue* s_lastDirectQueue = nullptr;

static void EnsureThreadAttachedToIl2Cpp()
{
    static thread_local bool s_attached = false;
    if (!s_attached)
    {
        if (il2cpp_thread_current() == nullptr)
        {
            auto domain = il2cpp_domain_get();
            if (domain)
                il2cpp_thread_attach(domain);
        }
        s_attached = true;
    }
}

static bool IsMainGameSwapChain(IDXGISwapChain* pSwapChain, DXGI_SWAP_CHAIN_DESC& outDesc)
{
    if (!pSwapChain)
        return false;
    if (FAILED(pSwapChain->GetDesc(&outDesc)))
        return false;
    if (!outDesc.OutputWindow || !IsWindow(outDesc.OutputWindow))
        return false;
    if (outDesc.BufferDesc.Width < 320 || outDesc.BufferDesc.Height < 200)
        return false;

    DWORD wndPid = 0;
    GetWindowThreadProcessId(outDesc.OutputWindow, &wndPid);
    if (wndPid != GetCurrentProcessId())
        return false;
    return true;
}

static DXGI_FORMAT ResolveRtvFormat(DXGI_FORMAT resourceFmt, DXGI_FORMAT swapDescFmt)
{
    switch (resourceFmt)
    {
        case DXGI_FORMAT_R8G8B8A8_TYPELESS:     return DXGI_FORMAT_R8G8B8A8_UNORM;
        case DXGI_FORMAT_B8G8R8A8_TYPELESS:     return DXGI_FORMAT_B8G8R8A8_UNORM;
        case DXGI_FORMAT_R10G10B10A2_TYPELESS:  return DXGI_FORMAT_R10G10B10A2_UNORM;
        case DXGI_FORMAT_R16G16B16A16_TYPELESS: return DXGI_FORMAT_R16G16B16A16_FLOAT;
        case DXGI_FORMAT_UNKNOWN:
            return (swapDescFmt != DXGI_FORMAT_UNKNOWN) ? swapDescFmt : DXGI_FORMAT_R8G8B8A8_UNORM;
        default:
            return resourceFmt;
    }
}

// Returns false if the GPU didn't get there in time, so what it uses must not be touched. A removed device
// counts as done: its fences jump to the highest value.
static bool WaitForDx12Fence(UINT64 value, DWORD timeoutMs)
{
    if (!g_dx12Fence || !g_dx12FenceEvent)
        return true; // nothing was submitted yet

    const ULONGLONG deadline = GetTickCount64() + timeoutMs;
    // An earlier wait that timed out can still signal the event later, so only the fence itself is trusted
    while (g_dx12Fence->GetCompletedValue() < value)
    {
        const ULONGLONG now = GetTickCount64();
        if (now >= deadline || FAILED(g_dx12Fence->SetEventOnCompletion(value, g_dx12FenceEvent)))
            return false;
        WaitForSingleObject(g_dx12FenceEvent, static_cast<DWORD>(deadline - now));
    }
    return true;
}

// Waits for every overlay we submitted. Returns false if the GPU is still using our resources.
static bool ReleaseDx12BackBuffers()
{
    const bool idle = WaitForDx12Fence(g_dx12FenceValue, kDx12IdleTimeoutMs);
    if (!idle)
        il2cppi_log_write("Timed out waiting for the GPU to finish the overlay");

    // Released even then: ResizeBuffers fails while we hold references. The swap chain has its own, and
    // whoever resizes or destroys it has to wait for the GPU anyway.
    for (auto& b : g_dx12BackBuffers)
    {
        if (b.resource)
            b.resource->Release();
    }
    g_dx12BackBuffers.clear();
    if (g_dx12RtvHeap) { g_dx12RtvHeap->Release(); g_dx12RtvHeap = nullptr; }
    g_dx12BackBuffersReady = false;
    return idle;
}

static bool CreateDx12BackBuffers(IDXGISwapChain3* sc3)
{
    ReleaseDx12BackBuffers();
    if (!sc3 || !g_dx12Device)
        return false;

    DXGI_SWAP_CHAIN_DESC desc{};
    if (FAILED(sc3->GetDesc(&desc)))
        return false;

    UINT bufCount = desc.BufferCount;
    if (bufCount < 1) bufCount = 1;
    if (bufCount > 8) bufCount = 8;

    D3D12_DESCRIPTOR_HEAP_DESC rtvHeapDesc{};
    rtvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    rtvHeapDesc.NumDescriptors = bufCount;
    rtvHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
    if (FAILED(g_dx12Device->CreateDescriptorHeap(&rtvHeapDesc, IID_PPV_ARGS(&g_dx12RtvHeap))) || !g_dx12RtvHeap)
        return false;

    const UINT rtvInc = g_dx12Device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    D3D12_CPU_DESCRIPTOR_HANDLE rtvStart = g_dx12RtvHeap->GetCPUDescriptorHandleForHeapStart();

    g_dx12BackBuffers.resize(bufCount);
    DXGI_FORMAT resolvedFmt = DXGI_FORMAT_UNKNOWN;

    for (UINT i = 0; i < bufCount; i++)
    {
        Dx12BackBuffer& backBuffer = g_dx12BackBuffers[i];
        if (FAILED(sc3->GetBuffer(i, IID_PPV_ARGS(&backBuffer.resource))) || !backBuffer.resource)
        {
            ReleaseDx12BackBuffers();
            return false;
        }
        if (i == 0)
            resolvedFmt = ResolveRtvFormat(backBuffer.resource->GetDesc().Format, desc.BufferDesc.Format);

        D3D12_RENDER_TARGET_VIEW_DESC rtvDesc{};
        rtvDesc.Format = resolvedFmt;
        rtvDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
        backBuffer.rtvHandle.ptr = rtvStart.ptr + static_cast<SIZE_T>(i) * rtvInc;
        g_dx12Device->CreateRenderTargetView(backBuffer.resource, &rtvDesc, backBuffer.rtvHandle);
    }

    g_dx12RtvFormat = resolvedFmt;
    g_dx12BackBuffersReady = true;
    return true;
}

static std::atomic<bool> g_wndProcHooked{ false };
static std::atomic<int>  g_wndProcCalls{ 0 }; // messages being handled in our WndProc right now

static void HookWndProc(HWND hwnd)
{
    G::windowHwnd = hwnd;
    // Stored first, because the window's thread can call our WndProc as soon as it is installed
    G::oWndProc = (WNDPROC)GetWindowLongPtr(hwnd, GWLP_WNDPROC);
    if (SetWindowLongPtr(hwnd, GWLP_WNDPROC, (__int3264)(LONG_PTR)WndProc))
        g_wndProcHooked = true;
}

static void RestoreWndProcIfHooked()
{
    // G::oWndProc stays set: a message can still be on its way through our WndProc
    if (g_wndProcHooked.exchange(false))
        SetWindowLongPtr(G::windowHwnd, GWLP_WNDPROC, (LONG_PTR)G::oWndProc.load());
}

bool Hooks::WaitForWndProcExit(DWORD timeoutMs)
{
    const ULONGLONG deadline = GetTickCount64() + timeoutMs;
    // Once the window's thread has answered, every message it picked up earlier has either been handled or is
    // further up its stack, waiting for a nested message loop (as when dragging the window). The latter are in
    // g_wndProcCalls. Asking again afterwards covers the instructions between counting down and returning.
    const auto windowThreadAnswers = [deadline]
    {
        while (IsWindow(G::windowHwnd))
        {
            const ULONGLONG now = GetTickCount64();
            if (now >= deadline)
                return false;
            DWORD_PTR result = 0;
            if (SendMessageTimeout(G::windowHwnd, WM_NULL, 0, 0, SMTO_NORMAL, static_cast<UINT>(deadline - now), &result))
                break;
            Sleep(1);
        }
        return true;
    };

    if (!windowThreadAnswers())
        return false;
    while (g_wndProcCalls != 0)
    {
        if (GetTickCount64() >= deadline)
            return false;
        Sleep(1);
    }
    return windowThreadAnswers();
}

static void ShutdownRenderBackend()
{
    G::initialized = false;
    RestoreWndProcIfHooked();

    if (g_renderBackend == RenderBackend::D3D11)
    {
        {
            std::lock_guard<std::mutex> lock(G::imguiMtx); // our WndProc may be using ImGui
            if (ImGui::GetCurrentContext())
            {
                ImGui_ImplDX11_Shutdown();
                ImGui_ImplWin32_Shutdown();
                ImGui::DestroyContext();
            }
        }
        if (G::mainRenderTargetView) { G::mainRenderTargetView->Release(); G::mainRenderTargetView = NULL; }
        if (G::pContext) { G::pContext->Release(); G::pContext = NULL; }
        if (G::pDevice) { G::pDevice->Release(); G::pDevice = NULL; }
    }
    else if (g_renderBackend == RenderBackend::D3D12)
    {
        // If the GPU is stuck, whatever it may still be using is leaked rather than freed under it
        const bool idle = ReleaseDx12BackBuffers();
        {
            std::lock_guard<std::mutex> lock(G::imguiMtx); // our WndProc may be using ImGui
            if (ImGui::GetCurrentContext())
            {
                if (idle)
                    ImGui_ImplDX12_Shutdown();
                ImGui_ImplWin32_Shutdown();
                if (idle)
                    ImGui::DestroyContext();
                else
                    ImGui::SetCurrentContext(nullptr);
            }
        }
        if (idle)
        {
            for (auto& frame : g_dx12Frames)
            {
                if (frame.cmdAllocator)
                    frame.cmdAllocator->Release();
            }
            if (g_dx12CmdList) g_dx12CmdList->Release();
            g_dx12SrvAlloc.Destroy();
            if (g_dx12Fence) g_dx12Fence->Release();
            if (g_dx12FenceEvent) CloseHandle(g_dx12FenceEvent);
            if (g_dx12CommandQueue) g_dx12CommandQueue->Release();
            if (g_dx12Device) g_dx12Device->Release();
        }
        for (auto& frame : g_dx12Frames)
            frame = {};
        g_dx12CmdList = nullptr;
        g_dx12SrvAlloc.heap = nullptr;
        g_dx12Fence = nullptr;
        g_dx12FenceEvent = nullptr;
        g_dx12FenceValue = 0;
        g_dx12CommandQueue = nullptr;
        g_dx12Device = nullptr;
    }

    {
        std::lock_guard<std::mutex> qLock(g_dx12QueueMtx);
        g_dx12TargetDevice = nullptr;
        if (g_dx12CapturedQueue) { g_dx12CapturedQueue->Release(); g_dx12CapturedQueue = nullptr; }
    }

    g_activeSwapChain = nullptr;
    g_renderBackend = RenderBackend::None;
}

static bool TryHookD3D12ExecuteCommandLists(ID3D12Device* existingDevice = nullptr)
{
    if (g_dx12ExecHooked)
        return true;

    ID3D12Device* tempDevice = nullptr;
    ID3D12Device* dev = existingDevice;
    if (!dev)
    {
        HMODULE hD3D12 = GetModuleHandleW(L"d3d12.dll");
        if (!hD3D12)
            return false;

        using PFN_D3D12CreateDevice = HRESULT(WINAPI*)(IUnknown*, D3D_FEATURE_LEVEL, REFIID, void**);
        auto pfnCreate = reinterpret_cast<PFN_D3D12CreateDevice>(GetProcAddress(hD3D12, "D3D12CreateDevice"));
        if (!pfnCreate)
            return false;

        if (FAILED(pfnCreate(nullptr, D3D_FEATURE_LEVEL_11_0, __uuidof(ID3D12Device), reinterpret_cast<void**>(&tempDevice))) || !tempDevice)
            return false;
        dev = tempDevice;
    }

    D3D12_COMMAND_QUEUE_DESC qDesc{};
    qDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    qDesc.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;
    ID3D12CommandQueue* tempQueue = nullptr;
    void* pfnExec = nullptr;
    if (SUCCEEDED(dev->CreateCommandQueue(&qDesc, IID_PPV_ARGS(&tempQueue))) && tempQueue)
    {
        pfnExec = (*reinterpret_cast<void***>(tempQueue))[10]; // ID3D12CommandQueue::ExecuteCommandLists
        tempQueue->Release();
    }
    if (tempDevice)
        tempDevice->Release();

    if (!pfnExec)
        return false;

    HookAttach(pfnExec, reinterpret_cast<PVOID>(&Hooks::hkExecuteCommandLists),
        reinterpret_cast<PVOID*>(&g_oExecuteCommandLists), "ID3D12CommandQueue::ExecuteCommandLists");
    g_dx12ExecHooked = (g_oExecuteCommandLists != nullptr);
    if (g_dx12ExecHooked)
        il2cppi_log_write("Hooked ID3D12CommandQueue::ExecuteCommandLists for DX12 compatibility");
    return g_dx12ExecHooked;
}

static void RenderImGuiOnSwapChain(IDXGISwapChain* pSwapChain, UINT Flags);

static HRESULT __stdcall hkDx12Present(IDXGISwapChain* sc, UINT sync, UINT flags)
{
    if (!s_inPresent)
    {
        ScopedBoolFlag guard(s_inPresent, true);
        RenderImGuiOnSwapChain(sc, flags);
    }
    return g_oDx12Present(sc, sync, flags);
}

static HRESULT __stdcall hkDx12Present1(IDXGISwapChain1* sc, UINT sync, UINT flags, const DXGI_PRESENT_PARAMETERS* params)
{
    if (!s_inPresent)
    {
        ScopedBoolFlag guard(s_inPresent, true);
        RenderImGuiOnSwapChain(sc, flags);
    }
    return g_oDx12Present1(sc, sync, flags, params);
}

static HRESULT __stdcall hkDx12ResizeBuffers(IDXGISwapChain* sc, UINT bufCount, UINT w, UINT h, DXGI_FORMAT fmt, UINT flags)
{
    {
        std::lock_guard<std::mutex> lock(g_renderMtx);
        if (sc == g_activeSwapChain && g_renderBackend == RenderBackend::D3D12)
            ReleaseDx12BackBuffers();
    }
    return g_oDx12ResizeBuffers(sc, bufCount, w, h, fmt, flags);
}

static bool InitRenderHooks()
{
    MH_STATUS mhStatus = MH_Initialize();
    if (mhStatus != MH_OK && mhStatus != MH_ERROR_ALREADY_INITIALIZED)
    {
        il2cppi_log_write("MH_Initialize failed: " + HookErrorToString(mhStatus));
        return false;
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"GTFOHaxDummyDXClass";
    RegisterClassExW(&wc);

    HWND dummyWnd = CreateWindowW(wc.lpszClassName, L"GTFOHaxDummyDX", WS_OVERLAPPEDWINDOW,
        0, 0, 100, 100, nullptr, nullptr, wc.hInstance, nullptr);
    if (!dummyWnd)
    {
        UnregisterClassW(wc.lpszClassName, wc.hInstance);
        return false;
    }

    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferDesc.Width = 100;
    sd.BufferDesc.Height = 100;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.SampleDesc.Count = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.BufferCount = 1;
    sd.OutputWindow = dummyWnd;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;

    const D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1 };
    D3D_FEATURE_LEVEL obtained{};
    IDXGISwapChain* dummySc = nullptr;
    ID3D11Device* dummyDev = nullptr;
    ID3D11DeviceContext* dummyCtx = nullptr;

    HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
        levels, 2, D3D11_SDK_VERSION, &sd, &dummySc, &dummyDev, &obtained, &dummyCtx);
    if (FAILED(hr) || !dummySc)
    {
        DestroyWindow(dummyWnd);
        UnregisterClassW(wc.lpszClassName, wc.hInstance);
        return false;
    }

    void** scVtbl = *reinterpret_cast<void***>(dummySc);
    void* pfnPresent = scVtbl[8];
    void* pfnResizeBuffers = scVtbl[13];
    void* pfnPresent1 = nullptr;

    IDXGISwapChain1* dummySc1 = nullptr;
    if (SUCCEEDED(dummySc->QueryInterface(__uuidof(IDXGISwapChain1), reinterpret_cast<void**>(&dummySc1))) && dummySc1)
    {
        void** sc1Vtbl = *reinterpret_cast<void***>(dummySc1);
        pfnPresent1 = sc1Vtbl[22];
        dummySc1->Release();
    }

    dummySc->Release();
    dummyCtx->Release();
    dummyDev->Release();
    void* pfnDx12Present = nullptr;
    void* pfnDx12Present1 = nullptr;
    void* pfnDx12ResizeBuffers = nullptr;

    // If d3d12.dll is already loaded (e.g. ForgeFrameGen Present Bridge), also probe a D3D12
    // FLIP_DISCARD SwapChain in case dxgi.dll uses a separate vtable from D3D11 DISCARD,
    // and hook ID3D12CommandQueue::ExecuteCommandLists immediately.
    if (HMODULE hD3D12 = GetModuleHandleW(L"d3d12.dll"))
    {
        HMODULE hDXGI = GetModuleHandleW(L"dxgi.dll");
        using PFN_D3D12CreateDevice = HRESULT(WINAPI*)(IUnknown*, D3D_FEATURE_LEVEL, REFIID, void**);
        using PFN_CreateDXGIFactory1 = HRESULT(WINAPI*)(REFIID, void**);
        auto pfnCreateDev12 = reinterpret_cast<PFN_D3D12CreateDevice>(GetProcAddress(hD3D12, "D3D12CreateDevice"));
        auto pfnCreateFac1 = hDXGI ? reinterpret_cast<PFN_CreateDXGIFactory1>(GetProcAddress(hDXGI, "CreateDXGIFactory1")) : nullptr;

        if (pfnCreateDev12)
        {
            ID3D12Device* dummyDev12 = nullptr;
            if (SUCCEEDED(pfnCreateDev12(nullptr, D3D_FEATURE_LEVEL_11_0, __uuidof(ID3D12Device), reinterpret_cast<void**>(&dummyDev12))) && dummyDev12)
            {
                TryHookD3D12ExecuteCommandLists(dummyDev12);

                if (pfnCreateFac1)
                {
                    IDXGIFactory4* fac4 = nullptr;
                    if (SUCCEEDED(pfnCreateFac1(__uuidof(IDXGIFactory4), reinterpret_cast<void**>(&fac4))) && fac4)
                    {
                        D3D12_COMMAND_QUEUE_DESC qDesc{};
                        qDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
                        ID3D12CommandQueue* dummyQ = nullptr;
                        if (SUCCEEDED(dummyDev12->CreateCommandQueue(&qDesc, IID_PPV_ARGS(&dummyQ))) && dummyQ)
                        {
                            DXGI_SWAP_CHAIN_DESC1 sc1Desc{};
                            sc1Desc.Width = 100;
                            sc1Desc.Height = 100;
                            sc1Desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
                            sc1Desc.SampleDesc.Count = 1;
                            sc1Desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
                            sc1Desc.BufferCount = 2;
                            sc1Desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
                            IDXGISwapChain1* dummyDx12Sc = nullptr;
                            if (SUCCEEDED(fac4->CreateSwapChainForHwnd(dummyQ, dummyWnd, &sc1Desc, nullptr, nullptr, &dummyDx12Sc)) && dummyDx12Sc)
                            {
                                void** dx12Vtbl = *reinterpret_cast<void***>(dummyDx12Sc);
                                pfnDx12Present = dx12Vtbl[8];
                                pfnDx12ResizeBuffers = dx12Vtbl[13];
                                pfnDx12Present1 = dx12Vtbl[22];
                                dummyDx12Sc->Release();
                            }
                            dummyQ->Release();
                        }
                        fac4->Release();
                    }
                }
                dummyDev12->Release();
            }
        }
    }

    DestroyWindow(dummyWnd);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);

    HookAttach(pfnPresent, reinterpret_cast<PVOID>(&Hooks::hkPresent),
        reinterpret_cast<PVOID*>(&G::oPresent), "IDXGISwapChain::Present");
    if (pfnPresent1 && pfnPresent1 != pfnPresent)
    {
        HookAttach(pfnPresent1, reinterpret_cast<PVOID>(&Hooks::hkPresent1),
            reinterpret_cast<PVOID*>(&g_oPresent1), "IDXGISwapChain1::Present1");
    }
    HookAttach(pfnResizeBuffers, reinterpret_cast<PVOID>(&Hooks::hkResizeBuffers),
        reinterpret_cast<PVOID*>(&g_oResizeBuffers), "IDXGISwapChain::ResizeBuffers");

    if (pfnDx12Present && pfnDx12Present != pfnPresent && pfnDx12Present != pfnPresent1)
    {
        HookAttach(pfnDx12Present, reinterpret_cast<PVOID>(&hkDx12Present),
            reinterpret_cast<PVOID*>(&g_oDx12Present), "IDXGISwapChain(DX12)::Present");
    }
    if (pfnDx12Present1 && pfnDx12Present1 != pfnPresent1 && pfnDx12Present1 != pfnPresent && pfnDx12Present1 != pfnDx12Present)
    {
        HookAttach(pfnDx12Present1, reinterpret_cast<PVOID>(&hkDx12Present1),
            reinterpret_cast<PVOID*>(&g_oDx12Present1), "IDXGISwapChain1(DX12)::Present1");
    }
    if (pfnDx12ResizeBuffers && pfnDx12ResizeBuffers != pfnResizeBuffers)
    {
        HookAttach(pfnDx12ResizeBuffers, reinterpret_cast<PVOID>(&hkDx12ResizeBuffers),
            reinterpret_cast<PVOID*>(&g_oDx12ResizeBuffers), "IDXGISwapChain(DX12)::ResizeBuffers");
    }

    return (G::oPresent != nullptr);
}

#define HOOKATTACH(fun) void (*fp ## fun)(void) = nullptr; \
                        HookAttach(reinterpret_cast<PVOID>(app::fun), reinterpret_cast<PVOID>(&Hooks::hk ## fun), reinterpret_cast<PVOID*>(&fp ## fun), #fun); \
                        hooks[#fun] = reinterpret_cast<LPVOID>(fp ## fun)
#define HOOKDETACH(fun) (HookDetach(reinterpret_cast<PVOID>(app::fun), #fun))

// The coroutines that show a menu bit by bit: the intro, the rundowns, the levels of one, the lobby, and the screen
// after a failed expedition. None of them waits for anything to load.
#define MENU_COROUTINES(X) \
    X(CM_PageIntro_Intro_Initializing_d_40) \
    X(CM_PageIntro_Intro_HSUScan_d_41) \
    X(CM_PageIntro_Intro_AfterInject_d_39) \
    X(CM_PageRundown_New_Intro_Cortex_d_183) \
    X(CM_PageRundown_New_Intro_RevealRundown_d_184) \
    X(CM_PageRundown_New_RundowReveal_d_181) \
    X(CM_PlayerLobbyBar_DoPlayIntro_d_111) \
    X(CM_LobbyScrollItem_DoPlayIntro_d_47) \
    X(CM_BoosterImplantSlot_DoPlayIntro_d_38) \
    X(CM_PageExpeditionFail_ExpeditionFailedSequence_d_18)

template <typename T>
static bool RunMenuCoroutine(const char* name, T* coroutine, MethodInfo* method)
{
    auto fpOFunc = reinterpret_cast<bool (*)(T*, MethodInfo*)>(hooks[name]);
    if (!Loading::fastMenus)
        return fpOFunc(coroutine, method);

    const Loading::MenuStep step;
    const bool running = fpOFunc(coroutine, method);
    if (running)
        Loading::ShortenWait(coroutine->fields.__2__current, 0.0f);
    return running;
}

#define HOOK_MENU_COROUTINE(type) \
    static bool hk ## type ## _MoveNext(app::type* __this, MethodInfo* method) \
    { \
        return RunMenuCoroutine(#type "_MoveNext", __this, method); \
    }
namespace Hooks
{
    MENU_COROUTINES(HOOK_MENU_COROUTINE)
}

void Hooks::InitHooks()
{
    MethodInfo* methodInfo = NULL;
    while (methodInfo == NULL)
    {
        methodInfo = *app::GameDataBlockBase_1_EnemyDataBlock__GetAllBlocks__MethodInfo;
        Sleep(100);
    }
    auto allBlocks = app::GameDataBlockBase_1_EnemyDataBlock__GetAllBlocks(methodInfo);
    for (int i = 0; i < allBlocks->max_length; i++)
    {
        auto block = allBlocks->vector[i];
        auto blockName = il2cppi_to_string(block->fields._._name_k__BackingField);
        auto blockPersID = block->fields._._persistentID_k__BackingField;
        if (blockName == "Striker_Boss" || blockName == "Cocoon"
            || blockName == "Squidward" || blockName == "SquidBoss_Big"
            || blockName == "SquidBoss_Big_Complex" || blockName == "SquidBoss_VS")
        {
            continue; //Ignore enemies that can't be spawned
        }
        std::replace(blockName.begin(), blockName.end(), '_', ' ');
        Enemy::enemyNames.push_back(blockName);
        Enemy::enemyIDs.insert(std::pair<std::string, int>(blockName, blockPersID));       
    }
    std::sort(Enemy::enemyNames.begin(), Enemy::enemyNames.end());

    bool hooked = false;
    while (!hooked)
    {
        if (InitRenderHooks())
            hooked = true;
        else
            Sleep(100);
    }

    il2cppi_log_write("Using MinHook for hooking");

    HOOKATTACH(Dam_PlayerDamageBase_OnIncomingDamage);
    HOOKATTACH(Dam_PlayerDamageBase_ModifyInfection);
    HOOKATTACH(Dam_PlayerDamageLocal_Hitreact);
    HOOKATTACH(FPS_RecoilSystem_ApplyRecoil);
    HOOKATTACH(Weapon_CastWeaponRay);
    HOOKATTACH(Weapon_CastWeaponRay_1);
    HOOKATTACH(PlayerAmmoStorage_UpdateBulletsInPack);
    HOOKATTACH(BulletWeapon_Fire);
    HOOKATTACH(Shotgun_Fire);
    HOOKATTACH(GlueGun_Updatepressure);
    HOOKATTACH(GlueGun_UpdateRecharging);
    HOOKATTACH(HackingMinigame_TimingGrid_StartGame);
    HOOKATTACH(HackingTool_UpdateHackSequence);
    HOOKATTACH(Interact_Hack_TriggerInteractionAction);
    HOOKATTACH(Interact_Timed_PlayerCheckInput);
    HOOKATTACH(CP_Bioscan_Core_Master_OnPlayerScanChangedCheckProgress);
    HOOKATTACH(CP_Bioscan_Core_Update);
    HOOKATTACH(PLOC_Base_GetHorizontalVelocityFromInput);
    HOOKATTACH(PlayerStamina_UseStamina);
    HOOKATTACH(PlayerStamina_LateUpdate);
    HOOKATTACH(BulletWeaponArchetype_Update);
    HOOKATTACH(MWS_ChargeUp_Enter);
    HOOKATTACH(ArtifactPickup_Core_Setup);
    HOOKATTACH(CommodityPickup_Core_Setup);
    HOOKATTACH(ConsumablePickup_Core_Setup);
    HOOKATTACH(CarryItemPickup_Core_Setup);
    HOOKATTACH(KeyItemPickup_Core_Setup);
    HOOKATTACH(GenericSmallPickupItem_Core_Setup);
    HOOKATTACH(ResourcePackPickup_Setup);
    HOOKATTACH(LG_HSU_Setup);
    HOOKATTACH(LG_BulkheadDoorController_Core_Setup);
    HOOKATTACH(LG_SecurityDoor_Setup);
    HOOKATTACH(LG_ComputerTerminal_Setup);

    HOOKATTACH(GameStateManager_ChangeState);
    HOOKATTACH(Application_Internal_ApplicationQuit);

    HOOKATTACH(Cursor_set_lockState);
    HOOKATTACH(Cursor_set_visible);

    HOOKATTACH(LocalPlayerAgent_Update);
    HOOKATTACH(LocalPlayerAgent_LateUpdate);
    HOOKATTACH(FPSCamera_OnPreCull);
    HOOKATTACH(FPSCamera_UpdateLocalPos);

    HOOKATTACH(Dam_EnemyDamageBase_ProcessReceivedDamage);
    HOOKATTACH(ArchetypeDataBlock_GetSentryDamage);
    HOOKATTACH(Dam_EnemyDamageLimb_ApplyWeakspotAndArmorModifiers);
    HOOKATTACH(Dam_EnemyDamageLimb_Custom_ApplyWeakspotAndArmorModifiers);
    HOOKATTACH(EnemyDetection_UpdateDirectionDistanceToTarget_Hibernate);
    HOOKATTACH(ScoutAntenna_CheckDetection);
    HOOKATTACH(ES_HitreactBase_PropagateHurt);
    HOOKATTACH(LG_SecurityDoor_TriggerLevelEventWithDelay_d_84_MoveNext);
    HOOKATTACH(NoiseManager_MakeNoise);
    HOOKATTACH(NoiseManager_ReceiveNoise);

    HOOKATTACH(PreLitVolume_Update);
    HOOKATTACH(PreLitVolume_CollectCommands);
    HOOKATTACH(FPSCamera_OnPostRender);
    HOOKATTACH(RenderPipe_CameraUpdate);
    HOOKATTACH(CM_SettingsInputField_Update);

    HOOKATTACH(PLOC_Downed_Enter);
    HOOKATTACH(PLOC_Downed_Update);
    HOOKATTACH(Dam_PlayerDamageLocal_OnRevive);

    HOOKATTACH(ElevatorRide_Update);
    HOOKATTACH(ElevatorRide_ElevatorEnd_d_115_MoveNext);
    HOOKATTACH(ElevatorRide_PlayerExit_d_119_MoveNext);
    HOOKATTACH(LG_Factory_Update);
#define ATTACH_MENU_COROUTINE(type) HOOKATTACH(type ## _MoveNext);
    MENU_COROUTINES(ATTACH_MENU_COROUTINE)
    HOOKATTACH(MainMenuGuiLayer_InjectSequence_d_63_MoveNext);
    HOOKATTACH(CM_PageExpeditionSuccess_Update);
    HOOKATTACH(CoroutineManager_SetActiveBlink);
    HOOKATTACH(CoroutineManager_RevealText);
    HOOKATTACH(CoroutineManager_EaseLocalPos);
    HOOKATTACH(CoroutineManager_EaseLocalRot);
    HOOKATTACH(CoroutineManager_EaseLocalScale);

    g_hooksEnabled = true;
    const MH_STATUS enabled = MH_EnableHook(MH_ALL_HOOKS);
    if (enabled != MH_OK)
    {
        il2cppi_log_write("Enabling the hooks failed: " + HookErrorToString(enabled));
        hookFailed = true;
    }

    if (hookFailed)
        il2cppi_log_write("Failed Initializing Hooks");
    else
        il2cppi_log_write("Initialized Hooks");
}

void Hooks::RemoveHooks(bool fullCleanup)
{
    static bool isRemoved = false;
    if (isRemoved) return;
    isRemoved = true;

    RestoreWndProcIfHooked();

    for (auto const& pair : hookTargets)
    {
        LPVOID target = pair.first;
        std::string functionName = pair.second;
        MH_STATUS remove_status = MH_RemoveHook(target);
        if (remove_status != MH_OK) {
            std::string error = "Hook removal failed for " + functionName + ", error: " + HookErrorToString(remove_status);
            il2cppi_log_write(error);
        }
    }

    if (fullCleanup)
    {
        {
            std::lock_guard<std::mutex> lock(g_renderMtx);
            ShutdownRenderBackend();
        }
        MH_Uninitialize();
#if defined(_M_X64) || defined(__x86_64__)
        FreeIndirectJmpStubPages();
#endif
    }
    else
    {
        G::initialized = false;
        MH_DisableHook(MH_ALL_HOOKS);
    }

    hookTargets.clear();
    hooks.clear();

    il2cppi_log_write("Detached Hooks");
}

// The host also gets the damage and infection of the other players and the bots
static bool IsLocalPlayer(app::Dam_PlayerDamageBase* damageBase)
{
    return app::Dam_PlayerDamageBase_GetBaseAgent(damageBase, nullptr) == reinterpret_cast<app::Agent*>(G::localPlayer);
}

bool Hooks::hkDam_PlayerDamageBase_OnIncomingDamage(app::Dam_PlayerDamageBase* __this, float damage, float originalDamage, app::Agent* source, MethodInfo* method)
{
    const bool isLocal = IsLocalPlayer(__this);
    if (isLocal && Player::godmodeToggleKey.isToggled())
        return false;

    if (isLocal && Player::localDamageToggleKey.isToggled())
    {
        damage *= Player::localDamageMulti;
        originalDamage *= Player::localDamageMulti;
    }
    else if (!isLocal && Player::teamDamageToggleKey.isToggled())
    {
        damage *= Player::teamDamageMulti;
        originalDamage *= Player::teamDamageMulti;
    }
    static auto fpOFunc = reinterpret_cast<bool(*)(app::Dam_PlayerDamageBase*, float, float, app::Agent*, MethodInfo*)>(hooks["Dam_PlayerDamageBase_OnIncomingDamage"]);
    return fpOFunc(__this, damage, originalDamage, source, method);
}

static bool s_revived = false; // the local player is still down, but already getting up
static std::chrono::steady_clock::time_point s_nextAutoRevive;
static int s_healthRefills = 0; // still to do after a revive
static std::chrono::steady_clock::time_point s_nextHealthRefill;

// The bots of a host go through the same code
static bool IsLocalPlayer(app::PLOC_Downed* downed)
{
    auto* localPlayer = app::PlayerManager_2_GetLocalPlayerAgent(nullptr);
    return localPlayer && downed->fields._.m_owner == localPlayer;
}

void Hooks::hkPLOC_Downed_Enter(app::PLOC_Downed* __this, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<void (*)(app::PLOC_Downed*, MethodInfo*)>(hooks["PLOC_Downed_Enter"]);
    fpOFunc(__this, method);

    if (!IsLocalPlayer(__this))
        return;
    s_revived = false;
    s_nextAutoRevive = {};
    s_healthRefills = 0;
}

void Hooks::hkPLOC_Downed_Update(app::PLOC_Downed* __this, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<void (*)(app::PLOC_Downed*, MethodInfo*)>(hooks["PLOC_Downed_Update"]);
    fpOFunc(__this, method);

    // The host decides, and refuses until it knows that we are down. So ask again until it works.
    const auto now = std::chrono::steady_clock::now();
    if (!Player::autoSelfReviveToggleKey.isToggled() || s_revived || now < s_nextAutoRevive || !IsLocalPlayer(__this))
        return;
    s_nextAutoRevive = now + std::chrono::milliseconds(300);
    Player::SelfRevive();
}

// Every game sets the health of a revived player by itself, at the moment when the player is up again. So it can only be
// filled after that. The host may hear of it a bit later than we do, and then only the second refill counts.
static void UpdateFullHealthRevive(app::LocalPlayerAgent* player)
{
    const auto now = std::chrono::steady_clock::now();
    auto* locomotion = player->fields._.Locomotion;
    auto* damage = player->fields._.Damage;
    if (s_healthRefills <= 0 || now < s_nextHealthRefill || !locomotion || !damage
        || locomotion->fields.m_currentStateEnum == app::PlayerLocomotion_PLOC_State__Enum::Downed)
        return;
    s_healthRefills--;
    s_nextHealthRefill = now + std::chrono::milliseconds(500);
    app::Dam_SyncedDamageBase_AddHealth(reinterpret_cast<app::Dam_SyncedDamageBase*>(damage),
        damage->fields._._HealthMax_k__BackingField, reinterpret_cast<app::Agent*>(player), nullptr);
}

void Hooks::hkDam_PlayerDamageLocal_OnRevive(app::Dam_PlayerDamageLocal* __this, app::pSetHealthData data, MethodInfo* method)
{
    s_revived = true;
    const bool fullHealth = Player::fullHpReviveToggleKey.isToggled();
    if (fullHealth)
        data.health.internalValue = 0xFFFF;

    static auto fpOFunc = reinterpret_cast<void (*)(app::Dam_PlayerDamageLocal*, app::pSetHealthData, MethodInfo*)>(hooks["Dam_PlayerDamageLocal_OnRevive"]);
    fpOFunc(__this, data, method);

    // That is only what we see. The host has its own number, and that is the one that counts.
    if (fullHealth)
        s_healthRefills = 2;
}

void Hooks::hkDam_PlayerDamageBase_ModifyInfection(app::Dam_PlayerDamageBase* __this, app::pInfection data, bool sync, bool updatePageMap, MethodInfo* method)
{
    if (Player::godmodeToggleKey.isToggled() && IsLocalPlayer(__this))
    {
        // Every player decides about their own infection and tells the others. The host has to know that there is
        // none, because its game takes the health.
        data.amount = 0.0f;
        data.mode = app::pInfectionMode__Enum::Set;
    }
    static auto fpOFunc = reinterpret_cast<void (*)(app::Dam_PlayerDamageBase*, app::pInfection, bool, bool, MethodInfo*)>(hooks["Dam_PlayerDamageBase_ModifyInfection"]);
    fpOFunc(__this, data, sync, updatePageMap, method);
}

void Hooks::hkDam_PlayerDamageLocal_Hitreact(app::Dam_PlayerDamageLocal* __this, float damage, app::Vector3 direction, bool triggerCameraShake, bool triggerGenericDialog, bool pushPlayer, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<void (*)(app::Dam_PlayerDamageLocal*, float, app::Vector3, bool, bool, bool, MethodInfo*)>(hooks["Dam_PlayerDamageLocal_Hitreact"]);
    fpOFunc(__this, damage, direction, !Player::noShakeToggleKey.isToggled(), triggerGenericDialog, pushPlayer, method);
}

// Adds up the shakes of melee hits, explosions, the elevator and the level. They still run out while they have no size.
void Hooks::hkFPSCamera_UpdateLocalPos(app::FPSCamera* __this, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<void (*)(app::FPSCamera*, MethodInfo*)>(hooks["FPSCamera_UpdateLocalPos"]);
    if (!Player::noShakeToggleKey.isToggled())
        return fpOFunc(__this, method);

    auto& camera = __this->fields;
    const float sizeX = camera.m_shakeSizeMulX, sizeY = camera.m_shakeSizeMulY, sizeRoll = camera.m_shakeSizeMulRoll;
    camera.m_shakeSizeMulX = camera.m_shakeSizeMulY = camera.m_shakeSizeMulRoll = 0.0f;
    fpOFunc(__this, method);
    camera.m_shakeSizeMulX = sizeX;
    camera.m_shakeSizeMulY = sizeY;
    camera.m_shakeSizeMulRoll = sizeRoll;
}

app::Vector2 Hooks::hkFPS_RecoilSystem_ApplyRecoil(app::FPS_RecoilSystem* __this, bool resetSimilarity, app::RecoilDataBlock* recoilData, MethodInfo* method)
{
    if (!Player::noRecoilToggleKey.isToggled())
    {
        static auto fpOFunc = reinterpret_cast<app::Vector2(*)(app::FPS_RecoilSystem*, bool, app::RecoilDataBlock*, MethodInfo*)>(hooks["FPS_RecoilSystem_ApplyRecoil"]);
        return fpOFunc(__this, resetSimilarity, recoilData, method);
    }

    __this->fields.m_concussionShakeIntensity = 0.0f;
    __this->fields.m_concussionShakeFrequency = 0.0f;
    __this->fields.m_concussionShakeOffset = 0.0f;
    __this->fields.m_concussionShakeDuration = 0.0f;
    __this->fields.m_concussionShakeTimer = 0.0f;

    __this->fields.m_spring = 0.0f;
    __this->fields.m_damp = 0.0f;
    __this->fields.recoilDir.x = 0.0f;
    __this->fields.recoilDir.y = 0.0f;
    __this->fields.m_lastRecoilDir.x = 0.0f;
    __this->fields.m_lastRecoilDir.y = 0.0f;
    __this->fields.m_lastRecoilDir.z = 0.0f;
    __this->fields.currentRecoilForce.x = 0.0f;
    __this->fields.currentRecoilForce.y = 0.0f;
    __this->fields.currentRecoilForceVP.x = 0.0f;
    __this->fields.currentRecoilForceVP.y = 0.0f;
    __this->fields.m_recoilRotateOffset.x = 0.0f;
    __this->fields.m_recoilRotateOffset.y = 0.0f;
    __this->fields.m_recoilRotateOffset.z = 0.0f;
    __this->fields.m_centerVP.x = 0.0f;
    __this->fields.m_centerVP.y = 0.0f;
    __this->fields.CurrentVSPos.x = 0.0f;
    __this->fields.CurrentVSPos.y = 0.0f;
    __this->fields.m_FPS_SightOffset_Property.x = 0.0f;
    __this->fields.m_FPS_SightOffset_Property.y = 0.0f;
    __this->fields.m_FPS_SightOffset_Property.z = 0.0f;
    __this->fields.m_FPS_SightOffset_Property.w = 0.0f;
    __this->fields.m_tempWP.x = 0.0f;
    __this->fields.m_tempWP.y = 0.0f;
    __this->fields.m_tempWP.z = 0.0f;
    __this->fields.loops = 0.0f;
    __this->fields.m_autoInertiaDampen = 0.0f;
    __this->fields.m_autoInertiaSpring = 0.0f;
    __this->fields.m_autoInertiaStopTime = 0.0f;
    __this->fields.m_autoInertiaFadeDuration = 0.0f;

    __this->fields.m_returnVector.x = 0.0f;
    __this->fields.m_returnVector.y = 0.0f;

    return __this->fields.m_returnVector;
}

bool Hooks::hkWeapon_CastWeaponRay(app::Transform* muzzle, app::Weapon_WeaponHitData** weaponRayData, int32_t altRayCastMask, MethodInfo* method)
{
    if (Player::noSpreadToggleKey.isToggled())
    {
        // This seems to only work on foam launcher
        (*weaponRayData)->fields.randomSpread = 0.0f;
    }
    static auto fpOFunc = reinterpret_cast<bool (*)(app::Transform*, app::Weapon_WeaponHitData**, int32_t, MethodInfo*)>(hooks["Weapon_CastWeaponRay"]);
    return fpOFunc(muzzle, weaponRayData, altRayCastMask, method);
}

bool Hooks::hkWeapon_CastWeaponRay_1(app::Transform* alignTransform, app::Weapon_WeaponHitData** weaponRayData, app::Vector3 originPos, int32_t altRayCastMask, MethodInfo* method)
{
    const bool hasRayData = (weaponRayData != nullptr && *weaponRayData != nullptr);
    if (s_localFire.active && hasRayData && Player::noSpreadToggleKey.isToggled())
    {
        // Works on rest of guns
        (*weaponRayData)->fields.randomSpread = 0.0f;
        (*weaponRayData)->fields.angOffsetX = 0.0f;
        (*weaponRayData)->fields.angOffsetY = 0.0f;
    }

    bool shouldRedirectRay = false;
    if (s_localFire.active && hasRayData)
    {
        if (!s_localFire.hasFirstOrigin)
        {
            s_localFire.firstOriginPos = originPos;
            s_localFire.hasFirstOrigin = true;
            const float firstRayDist = (*weaponRayData)->fields.maxRayDist;
            if (firstRayDist > 0.0f)
                s_localFire.initialMaxRayDist = firstRayDist;
        }

        const uint32_t callIdx = s_localFire.rayCallCount++;
        if (!s_localFire.isShotgun)
        {
            // BulletWeapon.Fire fires a single bullet; any CastWeaponRay call after the first
            // is a piercing continuation ray and must pass straight through untouched.
            shouldRedirectRay = (callIdx == 0);
        }
        else
        {
            // Shotgun.Fire loops over pellets, and piercing shotguns run an inner piercing loop
            // per pellet. Redirect only the initial ray of each pellet so piercing continuations
            // fly straight through the target instead of bouncing back into the same collider.
            const uint32_t curSearchID = s_localFire.weapon ? s_localFire.weapon->fields.m_damageSearchID : 0;
            const bool usesDamageSearchID = (curSearchID != s_localFire.initialDamageSearchID);

            const float odx = originPos.x - s_localFire.firstOriginPos.x;
            const float ody = originPos.y - s_localFire.firstOriginPos.y;
            const float odz = originPos.z - s_localFire.firstOriginPos.z;
            const bool atInitialOrigin = (odx * odx + ody * ody + odz * odz) < 1e-4f;
            const bool atFullRange = (s_localFire.initialMaxRayDist <= 0.0f)
                || ((*weaponRayData)->fields.maxRayDist >= s_localFire.initialMaxRayDist - 1e-3f);

            if (callIdx == 0)
            {
                shouldRedirectRay = true;
            }
            else if (usesDamageSearchID)
            {
                if (!s_localFire.hasRedirectedSearchID || curSearchID != s_localFire.lastRedirectedSearchID)
                    shouldRedirectRay = true;
                else
                    shouldRedirectRay = (atInitialOrigin && atFullRange);
            }
            else
            {
                shouldRedirectRay = (atInitialOrigin && atFullRange);
            }

            if (shouldRedirectRay && usesDamageSearchID)
            {
                s_localFire.hasRedirectedSearchID = true;
                s_localFire.lastRedirectedSearchID = curSearchID;
            }
        }
    }

    if (shouldRedirectRay && Aimbot::settings.silentAim && Aimbot::isSilentAiming)
    {
        Aimbot::ActiveTargetSnapshot snap = Aimbot::GetCurrentTargetSnapshot();
        if (snap.valid)
        {
            if (Aimbot::settings.GetMode() == Aimbot::AimMode::MagicBullet)
            {
                const int32_t maskBulletRay = (altRayCastMask > 0)
                    ? altRayCastMask
                    : (*app::LayerManager__TypeInfo)->static_fields->MASK_BULLETWEAPON_RAY;

                Aimbot::MagicBulletShot shot;

                if (s_localFire.hasCachedMagic
                    && snap.limb != nullptr
                    && s_localFire.cachedMagicLimb == snap.limb
                    && s_localFire.cachedMagicColliderId == snap.colliderInstanceId
                    && s_localFire.cachedMagicMask == maskBulletRay)
                {
                    shot = s_localFire.cachedMagicShot;
                }
                else
                {
                    shot = Aimbot::FindMagicBulletShot(snap, maskBulletRay);

                    if (snap.limb != nullptr)
                    {
                        s_localFire.hasCachedMagic = true;
                        s_localFire.cachedMagicLimb = snap.limb;
                        s_localFire.cachedMagicColliderId = snap.colliderInstanceId;
                        s_localFire.cachedMagicMask = maskBulletRay;
                        s_localFire.cachedMagicShot = shot;
                    }
                }

                originPos = shot.origin;
                (*weaponRayData)->fields.fireDir = shot.dir;

                if (!s_localFire.recordedVisuals)
                {
                    s_localFire.recordedVisuals = true;

                    // Record bullet ray using actual shooting parameters (once per shot)
                    if (Aimbot::settings.bulletRayEnabled)
                    {
                        float rayLength = shot.offset * 2.0f;
                        app::Vector3 rayEnd = {
                            originPos.x + shot.dir.x * rayLength,
                            originPos.y + shot.dir.y * rayLength,
                            originPos.z + shot.dir.z * rayLength
                        };
                        Aimbot::AddBulletRay(originPos, rayEnd);
                    }

                    // Record hit ghost effect - capture current skeleton positions (once per shot)
                    if (Aimbot::settings.hitGhostEnabled && snap.enemy != nullptr)
                    {
                        auto aimSnap = Enemy::enemiesReady.load();
                        if (aimSnap)
                        {
                            for (const auto& enemyInfo : *aimSnap)
                            {
                                if (enemyInfo && enemyInfo->enemyAgent == snap.enemy)
                                {
                                    std::map<app::HumanBodyBones__Enum, Enemy::Bone> currentBones;
                                    for (const auto& boneType : Enemy::WantedBones)
                                    {
                                        const Enemy::Bone* b = enemyInfo->getBone(boneType);
                                        if (b)
                                        {
                                            app::Transform* boneTransform = app::Animator_GetBoneTransform(
                                                snap.enemy->fields.Anim, boneType, NULL);
                                            if (boneTransform != nullptr)
                                            {
                                                Enemy::Bone bone = *b;
                                                app::Transform_get_position_Injected(boneTransform, &bone.position, NULL);
                                                currentBones[boneType] = bone;
                                            }
                                        }
                                    }
                                    if (!currentBones.empty())
                                    {
                                        Aimbot::AddHitGhost(currentBones);
                                    }
                                    break;
                                }
                            }
                        }
                    }
                }
            }
            else
            {
                // Normal silent aim: aim directly at the real-time validated collider point
                app::Vector3 newFireDir = Math::Vector3Sub(snap.aimPos, originPos);
                float lenSq = newFireDir.x * newFireDir.x + newFireDir.y * newFireDir.y + newFireDir.z * newFireDir.z;
                if (lenSq > 1e-6f)
                {
                    float invLen = 1.0f / sqrtf(lenSq);
                    (*weaponRayData)->fields.fireDir.x = newFireDir.x * invLen;
                    (*weaponRayData)->fields.fireDir.y = newFireDir.y * invLen;
                    (*weaponRayData)->fields.fireDir.z = newFireDir.z * invLen;
                }
            }
        }
    }

    static auto fpOFunc = reinterpret_cast<bool (*)(app::Transform*, app::Weapon_WeaponHitData**, app::Vector3, int32_t, MethodInfo*)>(hooks["Weapon_CastWeaponRay_1"]);
    return fpOFunc(alignTransform, weaponRayData, originPos, altRayCastMask, method);
}

float Hooks::hkPlayerAmmoStorage_UpdateBulletsInPack(app::PlayerAmmoStorage* __this, app::AmmoType__Enum ammoType, int32_t bulletCount, MethodInfo* method)
{
    // Works for glue gun, lock melter, mine deployer, resource pack, throw weapons
    if (Player::infiAmmoToggleKey.isToggled() && bulletCount < 0)
    {
        bulletCount = 0;
    }
    static auto fpOFunc = reinterpret_cast<float (*)(app::PlayerAmmoStorage*, app::AmmoType__Enum, int32_t, MethodInfo*)>(hooks["PlayerAmmoStorage_UpdateBulletsInPack"]);
    return fpOFunc(__this, ammoType, bulletCount, method);
}

void Hooks::hkBulletWeapon_Fire(app::BulletWeapon* __this, bool resetRecoilSimilarity, MethodInfo* method)
{
    // Works for normal bullet weapons
    if (Player::infiAmmoToggleKey.isToggled())
        __this->fields.m_clip++;

    bool isLocal = (__this != nullptr && G::localPlayer != nullptr
        && __this->fields._._._._Owner_k__BackingField == G::localPlayer);
    ScopedLocalWeaponFire firingGuard(isLocal, false, __this);

    static auto fpOFunc = reinterpret_cast<void (*)(app::BulletWeapon*, bool, MethodInfo*)>(hooks["BulletWeapon_Fire"]);
    fpOFunc(__this, resetRecoilSimilarity, method);
}

void Hooks::hkShotgun_Fire(app::Shotgun* __this, bool resetRecoilSimilarity, MethodInfo* method)
{
    // Works for shotguns
    if (Player::infiAmmoToggleKey.isToggled())
        __this->fields._.m_clip++;

    bool isLocal = (__this != nullptr && G::localPlayer != nullptr
        && __this->fields._._._._._Owner_k__BackingField == G::localPlayer);
    ScopedLocalWeaponFire firingGuard(isLocal, true, reinterpret_cast<app::BulletWeapon*>(__this));

    static auto fpOFunc = reinterpret_cast<void (*)(app::Shotgun*, bool, MethodInfo*)>(hooks["Shotgun_Fire"]);
    fpOFunc(__this, resetRecoilSimilarity, method);
}

void Hooks::hkGlueGun_Updatepressure(app::GlueGun* __this, app::PlayerInventoryBase_pSimpleItemSyncData* syncData, MethodInfo* method)
{
    if (Player::glueInstantToggleKey.isToggled())
        __this->fields.m_pressure = 1.0f;

    static auto fpOFunc = reinterpret_cast<void (*)(app::GlueGun*, app::PlayerInventoryBase_pSimpleItemSyncData*, MethodInfo*)>(hooks["GlueGun_Updatepressure"]);
    return fpOFunc(__this, syncData, method);
}

void Hooks::hkGlueGun_UpdateRecharging(app::GlueGun* __this, app::PlayerInventoryBase_pSimpleItemSyncData* syncData, MethodInfo* method)
{
    if (Player::glueInstantToggleKey.isToggled())
        __this->fields.m_rechargeTimer = 0.0f;

    static auto fpOFunc = reinterpret_cast<void (*)(app::GlueGun*, app::PlayerInventoryBase_pSimpleItemSyncData*, MethodInfo*)>(hooks["GlueGun_UpdateRecharging"]);
    return fpOFunc(__this, syncData, method);
}

void Hooks::hkHackingMinigame_TimingGrid_StartGame(app::HackingMinigame_TimingGrid* __this, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<void (*)(app::HackingMinigame_TimingGrid*, MethodInfo*)>(hooks["HackingMinigame_TimingGrid_StartGame"]);
    fpOFunc(__this, method);

    if (Player::instaHackToggleKey.isToggled())
        __this->fields.m_puzzleDone = true;
}

// What the player held before a hack took out the hacking tool
static app::InventorySlot__Enum g_slotBeforeHack = app::InventorySlot__Enum::None;

void Hooks::hkInteract_Hack_TriggerInteractionAction(app::Interact_Hack* __this, app::PlayerAgent* source, MethodInfo* method)
{
    // The tool is still in hand when a hack was aborted and is started again, so keep the slot from the first try
    auto* inventory = source ? source->fields.Inventory : nullptr;
    if (inventory && inventory->fields._WieldedSlot_k__BackingField != app::InventorySlot__Enum::HackingTool)
        g_slotBeforeHack = inventory->fields._WieldedSlot_k__BackingField;

    static auto fpOFunc = reinterpret_cast<void (*)(app::Interact_Hack*, app::PlayerAgent*, MethodInfo*)>(hooks["Interact_Hack_TriggerInteractionAction"]);
    fpOFunc(__this, source, method);
}

// Instant Interactions. The game starts the bar in the frame of the press and checks here in every later frame whether
// it is full. That is also how items in hand are placed, inserted and applied. Only the local player gets here, bots
// and other players have their own code.
bool Hooks::hkInteract_Timed_PlayerCheckInput(app::Interact_Timed* __this, app::PlayerAgent* agent, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<bool (*)(app::Interact_Timed*, app::PlayerAgent*, MethodInfo*)>(hooks["Interact_Timed_PlayerCheckInput"]);
    // Locks belong to Instant Hack
    if (!Player::instantInteractToggleKey.isToggled() || !__this->fields.m_localPlayerInteractInfo
        || std::string_view(il2cpp_class_get_name(reinterpret_cast<Il2CppClass*>(__this->klass))) == "Interact_Hack")
        return fpOFunc(__this, agent, method);

    const float progress = __this->fields.m_timerProgressRel;
    __this->fields.m_timerProgressRel = 1.0f;
    const bool done = fpOFunc(__this, agent, method);
    // The player let go or looked away. Others who revive the same teammate share this bar and must not find it full.
    if (!done && __this->fields.m_timerProgressRel == 1.0f)
        __this->fields.m_timerProgressRel = progress;
    return done;
}

// Instant Hack also skips the tool's own waits, which take 1.8 s before the lock opens and 2 s after it, and then
// puts the tool away. The game leaves it in hand.
void Hooks::hkHackingTool_UpdateHackSequence(app::HackingTool* __this, MethodInfo* method)
{
    const auto oldState = __this->fields.m_state;
    const bool instant = Player::instaHackToggleKey.isToggled();
    if (instant)
        __this->fields.m_stateTimer = -1.0f;

    static auto fpOFunc = reinterpret_cast<void (*)(app::HackingTool*, MethodInfo*)>(hooks["HackingTool_UpdateHackSequence"]);
    fpOFunc(__this, method);

    if (oldState != app::HackingTool_HackSequenceState__Enum::Done
        || __this->fields.m_state != app::HackingTool_HackSequenceState__Enum::Idle)
        return;

    const auto slot = g_slotBeforeHack;
    g_slotBeforeHack = app::InventorySlot__Enum::None;
    auto* owner = __this->fields._._._Owner_k__BackingField;
    if (instant && owner && owner->fields.Sync
        && slot != app::InventorySlot__Enum::None && app::PlayerBackpackManager_HasItem_Local(slot, nullptr))
        app::PlayerSync_WantsToWieldSlot(owner->fields.Sync, slot, false, nullptr);
}

// Instant Scan: snap a bioscan's progress to 1.0 once its requirement is met, so it only
// shortcuts scans you could already finish (Solo Scan relaxes the requirement separately).
// Master-only: this is the host's per-frame progress callback.
void Hooks::hkCP_Bioscan_Core_Master_OnPlayerScanChangedCheckProgress(app::CP_Bioscan_Core* __this, float scanProgress, app::List_1_Player_PlayerAgent_* playersInScan, int32_t inScanMax, app::Boolean__Array* reqObjsInScan, MethodInfo* method)
{
    if (Player::instantScanToggleKey.isToggled() && __this)
    {
        bool reqMet = false;
        if (__this->fields.m_reqItemsEnabled)
        {
            // Objective scan: complete once a required item is in range (items still required).
            if (reqObjsInScan)
            {
                for (int i = 0; i < reqObjsInScan->max_length; i++)
                {
                    if (reqObjsInScan->vector[i])
                    {
                        reqMet = true;
                        break;
                    }
                }
            }
        }
        else
        {
            // Player scan: mirror the host's player-count requirement. Solo Scan rewrites it to None.
            int inScan = playersInScan ? playersInScan->fields._size : 0;
            auto scanner = reinterpret_cast<app::CP_PlayerScanner*>(__this->fields.m_playerScanner);
            int req = scanner ? (int)scanner->fields.m_playerRequirement : (int)app::PlayerRequirement__Enum::None;
            if (req == (int)app::PlayerRequirement__Enum::All)
                reqMet = inScan > 0 && inScan >= inScanMax;
            // None / Solo: any occupant completes it. Solo really means "exactly one", but the
            // >=1 relaxation is intentional - don't tighten to == 1.
            else
                reqMet = inScan >= 1;
        }

        if (reqMet)
            scanProgress = 1.0f;
    }

    static auto fpOFunc = reinterpret_cast<void (*)(app::CP_Bioscan_Core*, float, app::List_1_Player_PlayerAgent_*, int32_t, app::Boolean__Array*, MethodInfo*)>(hooks["CP_Bioscan_Core_Master_OnPlayerScanChangedCheckProgress"]);
    fpOFunc(__this, scanProgress, playersInScan, inScanMax, reqObjsInScan, method);
}

// Solo Scan: relax m_playerRequirement to None so a lone player can run a team scan.
// Auto Scan: balloon the radius so the player always counts as inside. Each caches the real
// value and restores it on toggle-off. Master-only.
void Hooks::hkCP_Bioscan_Core_Update(app::CP_Bioscan_Core* __this, MethodInfo* method)
{
    if (__this && (*app::SNet__TypeInfo)->static_fields->_IsMaster_k__BackingField)
    {
        auto scanner = reinterpret_cast<app::CP_PlayerScanner*>(__this->fields.m_playerScanner);
        if (scanner)
        {
            if (IsActive(Player::soloScanToggleKey))
            {
                if (g_origScanReq.find(scanner) == g_origScanReq.end())
                    g_origScanReq[scanner] = (int)scanner->fields.m_playerRequirement;
                scanner->fields.m_playerRequirement = app::PlayerRequirement__Enum::None;
            }
            else
            {
                auto it = g_origScanReq.find(scanner);
                if (it != g_origScanReq.end())
                {
                    scanner->fields.m_playerRequirement = (app::PlayerRequirement__Enum)it->second;
                    g_origScanReq.erase(it);
                }
            }

            // Auto Scan: balloon the radius so the player always counts as inside. Player scans
            // only - objective scans (m_reqItemsEnabled) gauge the item's distance; leave it alone.
            constexpr float kAutoScanRadiusSqr = 1.0e20f; // dwarfs any in-level distance^2
            bool applyAuto = IsActive(Player::autoScanToggleKey) && !__this->fields.m_reqItemsEnabled;
            if (applyAuto)
            {
                if (g_origScanRadiusSqr.find(scanner) == g_origScanRadiusSqr.end())
                    g_origScanRadiusSqr[scanner] = scanner->fields.m_scanRadiusSqr;
                scanner->fields.m_scanRadiusSqr = kAutoScanRadiusSqr;
            }
            else
            {
                auto it = g_origScanRadiusSqr.find(scanner);
                if (it != g_origScanRadiusSqr.end())
                {
                    scanner->fields.m_scanRadiusSqr = it->second;
                    g_origScanRadiusSqr.erase(it);
                }
            }
        }
    }

    static auto fpOFunc = reinterpret_cast<void (*)(app::CP_Bioscan_Core*, MethodInfo*)>(hooks["CP_Bioscan_Core_Update"]);
    fpOFunc(__this, method);
}

// Speed modifier, local player only (gated on m_owner). GetHorizontalVelocityFromInput returns
// velocity AFTER the game's speed clamp, so scaling it uncaps speed without touching the shared
// PlayerDataBlock (would also speed up teammates/AI). Walk/run/crouch only; air/ladders differ.
app::Vector3 Hooks::hkPLOC_Base_GetHorizontalVelocityFromInput(app::PLOC_Base* __this, float moveSpeed, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<app::Vector3(*)(app::PLOC_Base*, float, MethodInfo*)>(hooks["PLOC_Base_GetHorizontalVelocityFromInput"]);
    app::Vector3 vel = fpOFunc(__this, moveSpeed, method);

    if (Player::speedModToggleKey.isToggled() && __this && G::localPlayer
        && __this->fields.m_owner == G::localPlayer)
    {
        float m = Player::speedMulti;
        vel.x *= m;
        vel.y *= m; // y is ~0 here, harmless
        vel.z *= m;
    }

    return vel;
}

// Only the player's own agent has stamina. The bots and the other players have no PlayerStamina, not even on the host.
void Hooks::hkPlayerStamina_UseStamina(app::PlayerStamina* __this, app::PlayerStamina_ActionCost cost, float deltaTime, MethodInfo* method)
{
    if (Player::infiStaminaToggleKey.isToggled())
        return;

    static auto fpOFunc = reinterpret_cast<void (*)(app::PlayerStamina*, app::PlayerStamina_ActionCost, float, MethodInfo*)>(hooks["PlayerStamina_UseStamina"]);
    fpOFunc(__this, cost, deltaTime, method);
}

// The game recovers stamina in here, but only after a rest, and in combat not all of it
void Hooks::hkPlayerStamina_LateUpdate(app::PlayerStamina* __this, MethodInfo* method)
{
    if (Player::infiStaminaToggleKey.isToggled())
    {
        if (__this->fields.m_currentStamina < 1.0f)
            app::PlayerStamina_ResetStamina(__this, nullptr);
        return;
    }

    static auto fpOFunc = reinterpret_cast<void (*)(app::PlayerStamina*, MethodInfo*)>(hooks["PlayerStamina_LateUpdate"]);
    fpOFunc(__this, method);
}

void Hooks::hkBulletWeaponArchetype_Update(app::BulletWeaponArchetype* __this, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<void (*)(app::BulletWeaponArchetype*, MethodInfo*)>(hooks["BulletWeaponArchetype_Update"]);

    // Full Auto: m_triggerNeedsPress is the only field separating auto from semi/burst archetypes.
    // Flip it false during Update so the game's own logic drives repeat fire, then restore it.
    if (Player::fullAutoToggleKey.isToggled() && __this)
    {
        bool savedTriggerNeedsPress = __this->fields.m_triggerNeedsPress;
        __this->fields.m_triggerNeedsPress = false;
        fpOFunc(__this, method);
        __this->fields.m_triggerNeedsPress = savedTriggerNeedsPress;
        return;
    }

    fpOFunc(__this, method);
}

// Instant Melee Charge: the game sets the time to full power when a charge starts, and divides the elapsed time by it
// in every frame. The warning and the swing that come by themselves have their own times.
void Hooks::hkMWS_ChargeUp_Enter(app::MWS_ChargeUp* __this, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<void (*)(app::MWS_ChargeUp*, MethodInfo*)>(hooks["MWS_ChargeUp_Enter"]);
    fpOFunc(__this, method);

    if (Player::instantMeleeChargeToggleKey.isToggled())
        __this->fields.m_maxDamageTime = 0.0001f; // not 0, because the elapsed time can be 0 too
}

// Objects can be set up twice, such as the HSU that is the objective
template <typename Item, typename Object>
static void AddWorldObject(std::vector<Item>& items, std::mutex& mtx, Object* Item::* member, Object* object)
{
    std::lock_guard<std::mutex> lock(mtx);
    if (std::none_of(items.begin(), items.end(), [&](const Item& item) { return item.*member == object; }))
        items.push_back(Item(object));
}

static void AddWorldObject(app::ConsumablePickup_Core* object)
{
    if (auto* pickupItem = reinterpret_cast<app::LG_PickupItem_Sync*>(object->fields.m_sync))
        AddWorldObject(ESP::worldItems, G::worldItemsMtx, &ESP::WorldPickupItem::pickupItem, pickupItem);
}
static void AddWorldObject(app::ArtifactPickup_Core* object) { AddWorldObject(ESP::worldArtifacts, G::worldArtifMtx, &ESP::WorldArtifactItem::artifactItem, object); }
static void AddWorldObject(app::CarryItemPickup_Core* object) { AddWorldObject(ESP::worldCarryItems, G::worldCarryMtx, &ESP::WorldCarryItem::carryItem, object); }
static void AddWorldObject(app::KeyItemPickup_Core* object) { AddWorldObject(ESP::worldKeys, G::worldKeyMtx, &ESP::WorldKeyItem::keyItem, object); }
static void AddWorldObject(app::GenericSmallPickupItem_Core* object) { AddWorldObject(ESP::worldGenerics, G::worldGenericMtx, &ESP::WorldGenericItem::genericItem, object); }
static void AddWorldObject(app::ResourcePackPickup* object) { AddWorldObject(ESP::worldResourcePacks, G::worldResourcePackMtx, &ESP::WorldResourceItem::resourceItem, object); }
static void AddWorldObject(app::LG_HSU* object) { AddWorldObject(ESP::worldHSUItems, G::worldHSUMtx, &ESP::WorldHSUItem::hsuItem, object); }
static void AddWorldObject(app::LG_BulkheadDoorController_Core* object) { AddWorldObject(ESP::worldBulkheadDCs, G::worldBulkheadMtx, &ESP::WorldBulkheadDC::bulkheadDC, object); }
static void AddWorldObject(app::LG_SecurityDoor* object) { AddWorldObject(ESP::worldSecurityDoors, G::worldSecurityDoorMtx, &ESP::WorldSecurityDoor::door, object); }
static void AddWorldObject(app::LG_ComputerTerminal* object) { AddWorldObject(ESP::worldTerminals, G::worldTerminalsMtx, &ESP::WorldTerminalItem::terminalItem, object); }

// The *_Setup hooks see all objects while the level is built. If the mod is loaded later than that, they have to be
// searched for once.
static bool s_missedSetup = true;

template <typename T>
static void AddExistingObjects(const char* ns, const char* name)
{
    size_t count = 0;
    const Il2CppAssembly** assemblies = il2cpp_domain_get_assemblies(il2cpp_domain_get(), &count);
    for (size_t i = 0; i < count; i++)
    {
        Il2CppClass* klass = il2cpp_class_from_name(il2cpp_assembly_get_image(assemblies[i]), ns, name);
        if (!klass)
            continue;
        auto* type = reinterpret_cast<app::Type*>(il2cpp_type_get_object(il2cpp_class_get_type(klass)));
        auto* objects = app::Object_1_FindObjectsOfType(type, NULL);
        for (size_t j = 0; objects && j < objects->max_length; j++)
            if (objects->vector[j])
                AddWorldObject(reinterpret_cast<T*>(objects->vector[j]));
        return;
    }
    il2cppi_log_write(std::string("ERROR: Class ") + name + " not found");
}

static void AddAllExistingObjects()
{
    AddExistingObjects<app::ConsumablePickup_Core>("", "ConsumablePickup_Core");
    AddExistingObjects<app::ArtifactPickup_Core>("", "ArtifactPickup_Core");
    AddExistingObjects<app::CarryItemPickup_Core>("", "CarryItemPickup_Core");
    AddExistingObjects<app::KeyItemPickup_Core>("", "KeyItemPickup_Core");
    AddExistingObjects<app::GenericSmallPickupItem_Core>("", "GenericSmallPickupItem_Core");
    AddExistingObjects<app::ResourcePackPickup>("Gear", "ResourcePackPickup");
    AddExistingObjects<app::LG_HSU>("", "LG_HSU");
    AddExistingObjects<app::LG_BulkheadDoorController_Core>("LevelGeneration", "LG_BulkheadDoorController_Core");
    AddExistingObjects<app::LG_SecurityDoor>("LevelGeneration", "LG_SecurityDoor");
    AddExistingObjects<app::LG_ComputerTerminal>("LevelGeneration", "LG_ComputerTerminal");
}

void Hooks::hkArtifactPickup_Core_Setup(app::ArtifactPickup_Core* __this, app::ArtifactCategory__Enum category, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<void (*)(app::ArtifactPickup_Core*, app::ArtifactCategory__Enum, MethodInfo*)>(hooks["ArtifactPickup_Core_Setup"]);
    fpOFunc(__this, category, method);

    AddWorldObject(__this);
}

void Hooks::hkCommodityPickup_Core_Setup(app::CommodityPickup_Core* __this, app::ItemDataBlock* data, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<void (*)(app::CommodityPickup_Core*, app::ItemDataBlock*, MethodInfo*)>(hooks["CommodityPickup_Core_Setup"]);
    return fpOFunc(__this, data, method);
}

void Hooks::hkConsumablePickup_Core_Setup(app::ConsumablePickup_Core* __this, app::ItemDataBlock* data, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<void (*)(app::ConsumablePickup_Core*, app::ItemDataBlock*, MethodInfo*)>(hooks["ConsumablePickup_Core_Setup"]);
    fpOFunc(__this, data, method);

    AddWorldObject(__this);
}

void Hooks::hkCarryItemPickup_Core_Setup(app::CarryItemPickup_Core* __this, app::ItemDataBlock* data, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<void (*)(app::CarryItemPickup_Core*, app::ItemDataBlock*, MethodInfo*)>(hooks["CarryItemPickup_Core_Setup"]);
    fpOFunc(__this, data, method);

    AddWorldObject(__this);
}

void Hooks::hkKeyItemPickup_Core_Setup(app::KeyItemPickup_Core* __this, app::ItemDataBlock* data, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<void (*)(app::KeyItemPickup_Core*, app::ItemDataBlock*, MethodInfo*)>(hooks["KeyItemPickup_Core_Setup"]);
    fpOFunc(__this, data, method);

    AddWorldObject(__this);
}

void Hooks::hkGenericSmallPickupItem_Core_Setup(app::GenericSmallPickupItem_Core* __this, app::ItemDataBlock* data, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<void (*)(app::GenericSmallPickupItem_Core*, app::ItemDataBlock*, MethodInfo*)>(hooks["GenericSmallPickupItem_Core_Setup"]);
    fpOFunc(__this, data, method);

    AddWorldObject(__this);
}

void Hooks::hkResourcePackPickup_Setup(app::ResourcePackPickup* __this, app::ItemDataBlock* data, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<void (*)(app::ResourcePackPickup*, app::ItemDataBlock*, MethodInfo*)>(hooks["ResourcePackPickup_Setup"]);
    fpOFunc(__this, data, method);

    AddWorldObject(__this);
}

void Hooks::hkLG_HSU_Setup(app::LG_HSU* __this, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<void (*)(app::LG_HSU*, MethodInfo*)>(hooks["LG_HSU_Setup"]);
    fpOFunc(__this, method);

    AddWorldObject(__this);
}

void Hooks::hkLG_BulkheadDoorController_Core_Setup(app::LG_BulkheadDoorController_Core* __this, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<void (*)(app::LG_BulkheadDoorController_Core*, MethodInfo*)>(hooks["LG_BulkheadDoorController_Core_Setup"]);
    fpOFunc(__this, method);

    AddWorldObject(__this);
}

void Hooks::hkLG_SecurityDoor_Setup(app::LG_SecurityDoor* __this, app::LG_Gate* gate, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<void (*)(app::LG_SecurityDoor*, app::LG_Gate*, MethodInfo*)>(hooks["LG_SecurityDoor_Setup"]);
    fpOFunc(__this, gate, method);

    AddWorldObject(__this);
}

// For terminals
void Hooks::hkLG_ComputerTerminal_Setup(app::LG_ComputerTerminal* __this, app::TerminalStartStateData* startStateData, app::TerminalPlacementData* terminalPlacementData, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<void (*)(app::LG_ComputerTerminal*, app::TerminalStartStateData*, app::TerminalPlacementData*, MethodInfo*)>(hooks["LG_ComputerTerminal_Setup"]);
    fpOFunc(__this, startStateData, terminalPlacementData, method);

    AddWorldObject(__this);
}

void Hooks::hkGameStateManager_ChangeState(app::eGameStateName__Enum nextState, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<void (*)(app::eGameStateName__Enum, MethodInfo*)>(hooks["GameStateManager_ChangeState"]);

    // Stop RenderESP and the enemy refresh thread before the game destroys the level. hkLocalPlayerAgent_Update
    // would clear inLevel too late: when we leave the session, the game destroys our player right after this.
    // Don't hold the lock while the game runs: it syncs with the render thread, which may be waiting for it.
    if (nextState != app::eGameStateName__Enum::InLevel)
    {
        std::unique_lock<std::shared_mutex> levelLock(G::levelMtx);
        G::inLevel = false;
        G::mainCamera = NULL;
        Enemy::ClearLevelCaches();
    }

    // From here on, no object of the next level can be missed
    if (nextState <= app::eGameStateName__Enum::Generating)
        s_missedSetup = false;

    Loading::OnGameStateChange(nextState);

    fpOFunc(nextState, method);

    // Back in the menu or lobby, so the level is gone. Don't clear these any earlier: a checkpoint reload
    // (InLevel -> ExpeditionFail -> InLevel) restores the objects in place, and *_Setup never re-fires to
    // refill the lists.
    if (nextState < app::eGameStateName__Enum::Generating)
    {
        // No restore needed - a real exit destroys the scanner objects with their fields.
        g_origScanReq.clear();
        g_origScanRadiusSqr.clear();

        G::worldItemsMtx.lock();
        ESP::worldItems.clear();
        G::worldItemsMtx.unlock();

        G::worldArtifMtx.lock();
        ESP::worldArtifacts.clear();
        G::worldArtifMtx.unlock();

        G::worldCarryMtx.lock();
        ESP::worldCarryItems.clear();
        G::worldCarryMtx.unlock();

        G::worldKeyMtx.lock();
        ESP::worldKeys.clear();
        G::worldKeyMtx.unlock();

        G::worldGenericMtx.lock();
        ESP::worldGenerics.clear();
        G::worldGenericMtx.unlock();

        G::worldResourcePackMtx.lock();
        ESP::worldResourcePacks.clear();
        G::worldResourcePackMtx.unlock();

        G::worldTerminalsMtx.lock();
        ESP::worldTerminals.clear();
        G::worldTerminalsMtx.unlock();

        G::worldHSUMtx.lock();
        ESP::worldHSUItems.clear();
        G::worldHSUMtx.unlock();

        G::worldBulkheadMtx.lock();
        ESP::worldBulkheadDCs.clear();
        G::worldBulkheadMtx.unlock();

        G::worldSecurityDoorMtx.lock();
        ESP::worldSecurityDoors.clear();
        G::worldSecurityDoorMtx.unlock();
    }
}

// Unity calls this on every quit (Application.Quit, Alt+F4, closing the window), once it can no longer be
// cancelled and before it destroys any objects.
void Hooks::hkApplication_Internal_ApplicationQuit(MethodInfo* method)
{
    il2cppi_log_write("Application is quitting. Shutting down...");
    G::gameQuit = true;
    Enemy::StopRefreshThread();
    Hooks::RemoveHooks(false);

    // Last: this wakes Run(), which does the same cleanup and would race us
    G::running = false;

    // Trampoline is invalid after RemoveHooks, call original directly
    app::Application_Internal_ApplicationQuit(method);
}

// Debug hook to get list of possible items
void Hooks::hkItemDataBlock_OnPostSetup(app::ItemDataBlock* __this, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<void (*)(app::ItemDataBlock*, MethodInfo*)>(hooks["ItemDataBlock_OnPostSetup"]);
    fpOFunc(__this, method);

    auto betterString = il2cppi_to_string(__this->fields._publicName_k__BackingField);
    auto termName = il2cppi_to_string(__this->fields._terminalItemShortName_k__BackingField);
    std::string itemStr = betterString + "    |    " + termName;
    il2cppi_log_write(itemStr);
}

// Track the game's last requested cursor state so opening/closing the menu or regaining focus
// while the menu is open immediately synchronizes Cursor.lockState / Cursor.visible on the
// Unity main thread without waiting for another focus or scene transition.
static std::atomic<int>  g_lastGameLockState{ static_cast<int>(app::CursorLockMode__Enum::None) };
static std::atomic<bool> g_hasGameLockState{ false };
static std::atomic<bool> g_lastGameCursorVisible{ false };
static std::atomic<bool> g_hasGameCursorVisible{ false };
static std::atomic<bool> g_cursorSyncNeeded{ false };
static std::atomic<bool> g_pendingReleaseCapture{ false };
static thread_local bool s_inInternalCursorSync = false;

static void ApplyCursorStateOnMainThread()
{
    if (!G::initialized || G::gameQuit)
        return;

    ScopedBoolFlag guard(s_inInternalCursorSync, true);
    if (G::showMenu)
    {
        app::Cursor_set_lockState(app::CursorLockMode__Enum::Confined, NULL);
        app::Cursor_set_visible(true, NULL);
    }
    else
    {
        if (g_hasGameLockState.load(std::memory_order_acquire))
            app::Cursor_set_lockState(static_cast<app::CursorLockMode__Enum>(g_lastGameLockState.load(std::memory_order_relaxed)), NULL);
        if (g_hasGameCursorVisible.load(std::memory_order_acquire))
            app::Cursor_set_visible(g_lastGameCursorVisible.load(std::memory_order_relaxed), NULL);
    }
}

void Hooks::hkCursor_set_lockState(app::CursorLockMode__Enum value, MethodInfo* method)
{
    if (!s_inInternalCursorSync)
    {
        g_lastGameLockState.store(static_cast<int>(value), std::memory_order_relaxed);
        g_hasGameLockState.store(true, std::memory_order_release);
    }

    if (G::initialized && G::showMenu)
        value = app::CursorLockMode__Enum::Confined;

    static auto fpOFunc = reinterpret_cast<void (*)(app::CursorLockMode__Enum, MethodInfo*)>(hooks["Cursor_set_lockState"]);
    fpOFunc(value, method);
}

void Hooks::hkCursor_set_visible(bool value, MethodInfo* method)
{
    if (!s_inInternalCursorSync)
    {
        g_lastGameCursorVisible.store(value, std::memory_order_relaxed);
        g_hasGameCursorVisible.store(true, std::memory_order_release);
    }

    if (G::initialized && G::showMenu)
        value = true;

    static auto fpOFunc = reinterpret_cast<void (*)(bool, MethodInfo*)>(hooks["Cursor_set_visible"]);
    fpOFunc(value, method);
}

// Drop dead entries (destroyed objects, e.g. picked up or gone after a reload), refresh
// distances on the survivors, then sort far-to-near.
template <typename T>
static void RefreshWorldVec(std::vector<T>& vec, std::mutex& mtx)
{
    std::lock_guard<std::mutex> lock(mtx);
    std::erase_if(vec, [](const T& item) { return !item.alive(); });
    for (T& item : vec) item.update();
    std::sort(vec.begin(), vec.end(), std::greater<T>());
}

// Set when hkFPSCamera_OnPreCull captured the camera since the last hkLocalPlayerAgent_Update
static bool s_cameraCaptured = false;

static void CaptureCamera()
{
    G::cameraFov = app::Camera_get_fieldOfView(G::mainCamera, NULL);
    G::cameraAspect = app::Camera_get_aspect(G::mainCamera, NULL);

    G::w2CamMatrix = app::Camera_get_worldToCameraMatrix(G::mainCamera, NULL);
    G::projMatrix = app::Camera_get_projectionMatrix(G::mainCamera, NULL);
    G::viewMatrix = Math::MatrixMult(G::projMatrix, G::w2CamMatrix);
    Enemy::CaptureRenderFrame(G::viewMatrix);
}

void Hooks::hkFPSCamera_OnPreCull(app::FPSCamera* __this, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<void (*)(app::FPSCamera*, MethodInfo*)>(hooks["FPSCamera_OnPreCull"]);
    fpOFunc(__this, method);

    // The game moves the camera in here, right before rendering. Any earlier and the ESP is drawn with the
    // previous frame's camera, so it trails behind when turning.
    // A checkpoint reload replaces the camera, so mainCamera may be gone until the next Update.
    if (G::inLevel && G::mainCamera != NULL
        && app::Object_1_op_Implicit(reinterpret_cast<app::Object_1*>(G::mainCamera), NULL))
    {
        CaptureCamera();
        s_cameraCaptured = true;
    }
}

void Hooks::hkLocalPlayerAgent_Update(app::LocalPlayerAgent* __this, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<void (*)(app::LocalPlayerAgent*, MethodInfo*)>(hooks["LocalPlayerAgent_Update"]);
    fpOFunc(__this, method);

    G::localPlayer = reinterpret_cast<app::PlayerAgent*>(__this);

    G::RunQueuedActions();
    UpdateFullHealthRevive(__this);

    if (g_cursorSyncNeeded.exchange(false, std::memory_order_acq_rel))
        ApplyCursorStateOnMainThread();

    // Cache Unity main-thread-only camera/screen/state data here so RenderESP stays crash-safe
    // even when Present runs on a DX12 / Frame Generation pacing thread.
    G::inLevel = (app::GameStateManager_get_CurrentStateName(NULL) == app::eGameStateName__Enum::InLevel);
    if (G::inLevel)
    {
        if (G::mainCamera == NULL || !app::Object_1_op_Implicit(reinterpret_cast<app::Object_1*>(G::mainCamera), NULL))
            G::mainCamera = app::Camera_get_main(NULL);

        G::screenHeight = app::Screen_get_height(NULL);
        G::screenWidth = app::Screen_get_width(NULL);

        // Normally hkFPSCamera_OnPreCull does this. Only step in when the player's camera isn't rendering.
        if (!s_cameraCaptured && G::mainCamera != NULL)
            CaptureCamera();
        s_cameraCaptured = false;
    }

    if (G::inLevel && s_missedSetup)
    {
        s_missedSetup = false;
        AddAllExistingObjects();
    }

    Rooms::Update();
    RefreshWorldVec(ESP::worldItems, G::worldItemsMtx);
    RefreshWorldVec(ESP::worldArtifacts, G::worldArtifMtx);
    RefreshWorldVec(ESP::worldCarryItems, G::worldCarryMtx);
    RefreshWorldVec(ESP::worldKeys, G::worldKeyMtx);
    RefreshWorldVec(ESP::worldGenerics, G::worldGenericMtx);
    RefreshWorldVec(ESP::worldResourcePacks, G::worldResourcePackMtx);
    RefreshWorldVec(ESP::worldTerminals, G::worldTerminalsMtx);
    RefreshWorldVec(ESP::worldHSUItems, G::worldHSUMtx);
    RefreshWorldVec(ESP::worldBulkheadDCs, G::worldBulkheadMtx);
    RefreshWorldVec(ESP::worldSecurityDoors, G::worldSecurityDoorMtx);

    Codes::Update(Player::showCodesToggleKey.isToggled());

    Aimbot::RunAimbot();
}

bool Hooks::hkDam_EnemyDamageBase_ProcessReceivedDamage(app::Dam_EnemyDamageBase* __this, float damage, app::Agent* damageSource,
    app::Vector3 position, app::Vector3 direction, app::ES_HitreactType__Enum hitreact, bool tryForceHitreact, int32_t limbID,
    float staggerDamageMulti, app::DamageNoiseLevel__Enum damageNoiseLevel,
    uint32_t gearCategoryId, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<bool (*)(app::Dam_EnemyDamageBase*, float, app::Agent*, app::Vector3, app::Vector3, app::ES_HitreactType__Enum, bool, int32_t, float, app::DamageNoiseLevel__Enum, uint32_t, MethodInfo*)>(hooks["Dam_EnemyDamageBase_ProcessReceivedDamage"]);

    if (Player::outgoingDamageToggleKey.isToggled() && damageSource == reinterpret_cast<app::Agent*>(G::localPlayer))
    {
        if (damage == 0.0f && s_pendingBulletDamage > 0.0f)
            damage = s_pendingBulletDamage;  // recover from UFloat16 underflow (e.g. Immortal's HealthMax=9999999)
        damage *= Player::outgoingDamageMulti;
    }
    s_pendingBulletDamage = 0.0f;

    bool retVal = fpOFunc(__this, damage, damageSource, position, direction, hitreact, tryForceHitreact, limbID, staggerDamageMulti, damageNoiseLevel, gearCategoryId, method);

    if ((*app::SNet__TypeInfo)->static_fields->_IsMaster_k__BackingField)
    {
        auto syncedDmg = reinterpret_cast<app::Dam_SyncedDamageBase*>(__this);
        //std::cout << "Trying to set health to: " << std::to_string(syncedDmg->fields._Health_k__BackingField) << std::endl;
        app::Dam_SyncedDamageBase_SendSetHealth(syncedDmg, syncedDmg->fields._Health_k__BackingField, NULL);
    }

    return retVal;
}

float Hooks::hkArchetypeDataBlock_GetSentryDamage(app::ArchetypeDataBlock* __this, app::PlayerAgent* owner, float distance, bool targetIsTagged, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<float (*)(app::ArchetypeDataBlock*, app::PlayerAgent*, float, bool, MethodInfo*)>(hooks["ArchetypeDataBlock_GetSentryDamage"]);
    float result = fpOFunc(__this, owner, distance, targetIsTagged, method);

    if (Player::turretDamageToggleKey.isToggled())
    {
        bool isLocal = (reinterpret_cast<app::Agent*>(owner) == reinterpret_cast<app::Agent*>(G::localPlayer));
        if (!Player::turretLocalOnly || isLocal)
            result *= Player::turretDamageMulti;
    }
    return result;
}

// Sleepers and scouts only look for players in the host's game
static bool HidesFromSleepers(const app::AgentTarget* target)
{
    return Player::stealthToggleKey.isToggled() && (*app::SNet__TypeInfo)->static_fields->_IsMaster_k__BackingField
        && target && target->fields.m_agent && target->fields.m_agent->fields.m_type == app::AgentType__Enum::Player;
}

// Stealth: to sleepers and patrolling scouts, every player is too far away to be seen or heard. Global's
// EnemyPlayerDetectionEnabled would also keep them asleep while they get hurt.
bool Hooks::hkEnemyDetection_UpdateDirectionDistanceToTarget_Hibernate(app::EnemyDetection* __this, app::AgentTarget* agentTarget, float distanceMax, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<bool (*)(app::EnemyDetection*, app::AgentTarget*, float, MethodInfo*)>(hooks["EnemyDetection_UpdateDirectionDistanceToTarget_Hibernate"]);
    const bool inRange = fpOFunc(__this, agentTarget, distanceMax, method);
    if (!HidesFromSleepers(agentTarget))
        return inRange;
    agentTarget->fields.m_detectionBuildup = 0.0f;
    return false;
}

// Stealth: a scout's feelers go through players
bool Hooks::hkScoutAntenna_CheckDetection(app::ScoutAntenna* __this, app::AgentTarget* t, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<bool (*)(app::ScoutAntenna*, app::AgentTarget*, MethodInfo*)>(hooks["ScoutAntenna_CheckDetection"]);
    return !HidesFromSleepers(t) && fpOFunc(__this, t, method);
}

// Stealth: hitting an enemy doesn't alert the ones around it, so killing a sleeper is silent. One that survives wakes up,
// and that still wakes others.
bool Hooks::hkES_HitreactBase_PropagateHurt(app::ES_HitreactBase* __this, float chance, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<bool (*)(app::ES_HitreactBase*, float, MethodInfo*)>(hooks["ES_HitreactBase_PropagateHurt"]);
    return !Player::stealthToggleKey.isToggled() && fpOFunc(__this, chance, method);
}

// Some levels script a noise for when a security door opens, to wake up what's behind it. Those are let through.
static bool isScriptedNoise = false;

bool Hooks::hkLG_SecurityDoor_TriggerLevelEventWithDelay_d_84_MoveNext(app::LG_SecurityDoor_TriggerLevelEventWithDelay_d_84* __this, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<bool (*)(app::LG_SecurityDoor_TriggerLevelEventWithDelay_d_84*, MethodInfo*)>(hooks["LG_SecurityDoor_TriggerLevelEventWithDelay_d_84_MoveNext"]);
    isScriptedNoise = true;
    const bool isWaiting = fpOFunc(__this, method);
    isScriptedNoise = false;
    return isWaiting;
}

// Loud noises of things. Those of players are found by the detection above. A client only passes them on to the host.
void Hooks::hkNoiseManager_MakeNoise(app::NM_NoiseData noiseData, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<void (*)(app::NM_NoiseData, MethodInfo*)>(hooks["NoiseManager_MakeNoise"]);
    if (!Player::ignoreNoisesToggleKey.isToggled() || isScriptedNoise || !(*app::SNet__TypeInfo)->static_fields->_IsMaster_k__BackingField)
        fpOFunc(noiseData, method);
}

// From other players. A scripted noise comes from them too, but the host's own game also makes it.
void Hooks::hkNoiseManager_ReceiveNoise(app::pNM_NoiseData data, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<void (*)(app::pNM_NoiseData, MethodInfo*)>(hooks["NoiseManager_ReceiveNoise"]);
    if (!Player::ignoreNoisesToggleKey.isToggled())
        fpOFunc(data, method);
}

float Hooks::hkDam_EnemyDamageLimb_ApplyWeakspotAndArmorModifiers(app::Dam_EnemyDamageLimb* __this, float dam, float precisionMulti, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<float (*)(app::Dam_EnemyDamageLimb*, float, float, MethodInfo*)>(hooks["Dam_EnemyDamageLimb_ApplyWeakspotAndArmorModifiers"]);

    if (Player::forceWeakspotToggleKey.isToggled() && __this->fields.m_type != app::eLimbDamageType__Enum::Weakspot)
    {
        auto limbs = __this->fields.m_base->fields.DamageLimbs;
        if (limbs)
        {
            app::Dam_EnemyDamageLimb* bestLimb = nullptr;
            float bestMulti = 0.0f;
            for (il2cpp_array_size_t i = 0; i < limbs->max_length; i++)
            {
                auto limb = limbs->vector[i];
                if (limb && limb->fields.m_type == app::eLimbDamageType__Enum::Weakspot
                    && limb->fields.m_weakspotDamageMulti > bestMulti)
                {
                    bestMulti = limb->fields.m_weakspotDamageMulti;
                    bestLimb = limb;
                }
            }
            if (bestLimb)
            {
                float effective = bestMulti * precisionMulti;
                if (effective < 1.0f) effective = 1.0f;
                float result = effective * dam * bestLimb->fields.m_armorDamageMulti;
                s_pendingBulletDamage = result;
                return result;
            }
            // No weakspot limb found (e.g. Charger, Snatcher) — use 3x, the most common multiplier
            float effective = 3.0f * precisionMulti;
            if (effective < 1.0f) effective = 1.0f;
            float result = effective * dam;
            s_pendingBulletDamage = result;
            return result;
        }
    }

    float result = fpOFunc(__this, dam, precisionMulti, method);
    s_pendingBulletDamage = result;
    return result;
}

float Hooks::hkDam_EnemyDamageLimb_Custom_ApplyWeakspotAndArmorModifiers(app::Dam_EnemyDamageLimb_Custom* __this, float dam, float precisionMulti, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<float (*)(app::Dam_EnemyDamageLimb_Custom*, float, float, MethodInfo*)>(hooks["Dam_EnemyDamageLimb_Custom_ApplyWeakspotAndArmorModifiers"]);

    if (Player::forceWeakspotToggleKey.isToggled() && __this->fields._.m_type != app::eLimbDamageType__Enum::Weakspot)
    {
        auto limbs = __this->fields._.m_base->fields.DamageLimbs;
        if (limbs)
        {
            app::Dam_EnemyDamageLimb* bestLimb = nullptr;
            float bestMulti = 0.0f;
            for (il2cpp_array_size_t i = 0; i < limbs->max_length; i++)
            {
                auto limb = limbs->vector[i];
                if (limb && limb->fields.m_type == app::eLimbDamageType__Enum::Weakspot
                    && limb->fields.m_weakspotDamageMulti > bestMulti)
                {
                    bestMulti = limb->fields.m_weakspotDamageMulti;
                    bestLimb = limb;
                }
            }
            if (bestLimb)
            {
                float effective = bestMulti * precisionMulti;
                if (effective < 1.0f) effective = 1.0f;
                float result = effective * dam * bestLimb->fields.m_armorDamageMulti;
                s_pendingBulletDamage = result;
                return result;
            }
            // No weakspot limb found — use 3x, the most common multiplier
            float effective = 3.0f * precisionMulti;
            if (effective < 1.0f) effective = 1.0f;
            float result = effective * dam;
            s_pendingBulletDamage = result;
            return result;
        }
    }

    float result = fpOFunc(__this, dam, precisionMulti, method);
    s_pendingBulletDamage = result;
    return result;
}

// When one of the text boxes in the game's settings was last being typed in
static std::chrono::steady_clock::time_point s_settingsTyping;

void Hooks::hkCM_SettingsInputField_Update(app::CM_SettingsInputField* __this, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<void (*)(app::CM_SettingsInputField*, MethodInfo*)>(hooks["CM_SettingsInputField_Update"]);
    fpOFunc(__this, method);

    // There are many of these, and a closed page stops updating them without ending the typing
    if (__this->fields.m_readingActive)
        s_settingsTyping = std::chrono::steady_clock::now();
}

static bool IsTypingInGame()
{
    // Also covers the chat of the lobby, where there is no focus state for it
    if (app::PlayerChatManager_get_InChatMode(NULL))
        return true;
    if (*app::FocusStateManager__TypeInfo && (*app::FocusStateManager__TypeInfo)->static_fields->Current
        && app::FocusStateManager_get_CurrentState(NULL) == app::eFocusState__Enum::ComputerTerminal)
        return true;
    return std::chrono::steady_clock::now() - s_settingsTyping < std::chrono::milliseconds(250);
}

void Hooks::hkRenderPipe_CameraUpdate(app::Camera* camera, app::RenderPipe_CameraData* cameraData, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<void (*)(app::Camera*, app::RenderPipe_CameraData*, MethodInfo*)>(hooks["RenderPipe_CameraUpdate"]);

    // Call original
    fpOFunc(camera, cameraData, method);

    // The player doesn't exist in the lobby, but there is always a camera
    KeyBind::typingInGame = IsTypingInGame();

    if (g_cursorSyncNeeded.exchange(false, std::memory_order_acq_rel))
        ApplyCursorStateOnMainThread();
}

// Replaces a value of the game until Restore. Our value has to be one that the game never uses: if it is gone, the
// game set a new one, and there is nothing to put back.
struct ReplacedValue
{
    const float ours;
    float* target = nullptr;
    float game = 0.0f;

    void Restore(float& value)
    {
        if (target == &value && value == ours)
            value = game;
        target = nullptr;
    }

    void Replace(float& value)
    {
        target = &value;
        game = value;
        value = ours;
    }
};

void Hooks::hkPreLitVolume_Update(app::PreLitVolume* __this, MethodInfo* method)
{
    // The game only sets the fog when it changes, so without our help it wouldn't come back until then
    static ReplacedValue density{ 1e-20f }, altitude{ -9999.0f };
    density.Restore(__this->fields.m_fogDensity);
    altitude.Restore(__this->fields.m_densityHeightAltitude);

    static auto fpOFunc = reinterpret_cast<void (*)(app::PreLitVolume*, MethodInfo*)>(hooks["PreLitVolume_Update"]);
    fpOFunc(__this, method);

    if (IsActive(Player::noFogToggleKey))
    {
        density.Replace(__this->fields.m_fogDensity);
        altitude.Replace(__this->fields.m_densityHeightAltitude);
    }
}

void Hooks::hkPreLitVolume_CollectCommands(app::PreLitVolume* __this, app::CommandBuffer* cmd, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<void (*)(app::PreLitVolume*, app::CommandBuffer*, MethodInfo*)>(
        hooks["PreLitVolume_CollectCommands"]);
    fpOFunc(__this, cmd, method);

    // Only for the camera of the level, not the ones of the lobby and the loadout page
    if (IsActive(Player::fullBrightToggleKey) && G::mainCamera != NULL && __this->fields.m_camera == G::mainCamera)
        FullBright::AddLight(__this, cmd);
}

void Hooks::hkFPSCamera_OnPostRender(app::FPSCamera* __this, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<void (*)(app::FPSCamera*, MethodInfo*)>(hooks["FPSCamera_OnPostRender"]);
    fpOFunc(__this, method);
    FullBright::AfterRender(__this->fields._PrelitVolume_k__BackingField);
}

static bool IsMenuBlockedInputMessage(UINT uMsg, LPARAM lParam)
{
    if (uMsg >= WM_MOUSEFIRST && uMsg <= WM_MOUSELAST)
        return true;
    if (uMsg >= WM_KEYFIRST && uMsg <= WM_KEYLAST)
        return true;

    switch (uMsg)
    {
    case WM_INPUT:
    case WM_MOUSEHOVER:
    case WM_MOUSELEAVE:
    case WM_IME_STARTCOMPOSITION:
    case WM_IME_ENDCOMPOSITION:
    case WM_IME_COMPOSITION:
    case WM_IME_SETCONTEXT:
    case WM_IME_NOTIFY:
    case WM_IME_CONTROL:
    case WM_IME_COMPOSITIONFULL:
    case WM_IME_SELECT:
    case WM_IME_CHAR:
    case WM_IME_REQUEST:
    case WM_IME_KEYDOWN:
    case WM_IME_KEYUP:
        return true;
    case WM_SETCURSOR:
        return LOWORD(lParam) == HTCLIENT;
    default:
        return false;
    }
}

// A message that ImGui doesn't get is lost: the key press does nothing, or the key stays down. The lock is only held
// for a moment, except while the overlay is set up or removed. That can be waiting for this thread, so give up then.
static bool LockImGuiForInput()
{
    const auto giveUp = std::chrono::steady_clock::now() + std::chrono::milliseconds(20);
    while (!G::imguiMtx.try_lock())
    {
        if (std::chrono::steady_clock::now() > giveUp)
            return false;
        std::this_thread::yield();
    }
    return true;
}

LRESULT __stdcall WndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    struct ScopedCall
    {
        ScopedCall() { ++g_wndProcCalls; }
        ~ScopedCall() { --g_wndProcCalls; }
    } scopedCall;

    const WNDPROC oWndProc = G::oWndProc ? G::oWndProc.load() : DefWindowProc;

    if (g_pendingReleaseCapture.exchange(false, std::memory_order_acq_rel))
    {
        if (::GetCapture() == hWnd)
            ::ReleaseCapture();
    }

    if (!G::initialized)
        return CallWindowProc(oWndProc, hWnd, uMsg, wParam, lParam);

    const bool menuOpen = G::showMenu;

    // ImGui does not consume WM_INPUT (Raw Input). Fast-path it without touching imguiMtx:
    // block Raw Input while the menu is open (DefWindowProc performs required RIM_INPUT cleanup),
    // and forward straight to Unity when closed.
    if (uMsg == WM_INPUT)
    {
        if (menuOpen)
            return DefWindowProc(hWnd, uMsg, wParam, lParam);
        return CallWindowProc(oWndProc, hWnd, uMsg, wParam, lParam);
    }

    const bool isTextInputMessage =
        uMsg == WM_CHAR ||
        uMsg == WM_SYSCHAR ||
        uMsg == WM_DEADCHAR ||
        uMsg == WM_SYSDEADCHAR ||
        uMsg == WM_UNICHAR ||
        uMsg == WM_IME_CHAR ||
        uMsg == WM_IME_COMPOSITION ||
        uMsg == WM_IME_STARTCOMPOSITION ||
        uMsg == WM_IME_ENDCOMPOSITION;

    if (!menuOpen && (isTextInputMessage || uMsg == WM_SETCURSOR))
        return CallWindowProc(oWndProc, hWnd, uMsg, wParam, lParam);

    if (LockImGuiForInput())
    {
        if (G::initialized) // may have been shut down since the check above
            ImGui_ImplWin32_WndProcHandler(hWnd, uMsg, wParam, lParam);
        G::imguiMtx.unlock();
    }

    // Only swallow user input messages while the menu is open. Always let window lifecycle,
    // activation, focus, sizing, and capture notifications reach Unity's original WndProc so
    // Application.isFocused / InControl focus state never desyncs after injection or Alt+Tab.
    if (menuOpen && IsMenuBlockedInputMessage(uMsg, lParam))
    {
        if (uMsg == WM_SETCURSOR || uMsg == WM_XBUTTONDOWN || uMsg == WM_XBUTTONUP || uMsg == WM_XBUTTONDBLCLK)
            return TRUE;
        return 0;
    }

    LRESULT res = CallWindowProc(oWndProc, hWnd, uMsg, wParam, lParam);

    // If Unity regained focus while our menu is open, UnityPlayer may re-apply its cached
    // CursorLockMode synchronously inside oWndProc. Re-sync our Confined/visible cursor
    // override on the next main-thread frame so the menu cursor stays usable.
    if (menuOpen && ((uMsg == WM_ACTIVATE && LOWORD(wParam) != WA_INACTIVE)
        || (uMsg == WM_ACTIVATEAPP && wParam != FALSE)
        || uMsg == WM_SETFOCUS))
    {
        g_cursorSyncNeeded.store(true, std::memory_order_release);
    }

    return res;
}

void Hooks::hkLocalPlayerAgent_LateUpdate(app::LocalPlayerAgent* __this, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<void (*)(app::LocalPlayerAgent*, MethodInfo*)>(hooks["LocalPlayerAgent_LateUpdate"]);
    fpOFunc(__this, method);

    Enemy::RefreshEnemyAgents();
    Enemy::UpdateEnemyVisibility();
}

static void InitImGuiContextAndFonts(HWND hwnd)
{
    ImGui::CreateContext();
    MenuStyle::Apply();

    ImGuiIO& io = ImGui::GetIO();
    ImFontConfig config;
    config.FontLoaderFlags |= ImGuiFreeTypeBuilderFlags_ForceAutoHint;
    // The lines of small letters are thinner than a pixel, which makes them darker than the color that was chosen
    ImFontConfig espConfig = config;
    espConfig.RasterizerMultiply = 1.5f;

#if ENABLE_CHINESE
    const ImWchar* chineseRanges = io.Fonts->GetGlyphRangesChineseFull();

    const char* chineseFonts[] = {
        "C:\\Windows\\Fonts\\msyh.ttc",    // Microsoft YaHei (Win7+)
        "C:\\Windows\\Fonts\\simhei.ttf",  // SimHei (older systems)
        "C:\\Windows\\Fonts\\simsun.ttc",  // SimSun (most compatible)
        "C:\\Windows\\Fonts\\msyhl.ttc",   // YaHei Light
        "C:\\Windows\\Fonts\\simkai.ttf",  // KaiTi
    };

    const char* loadedFontPath = nullptr;
    ImFont* menuFont = nullptr;
    for (const char* fontPath : chineseFonts) {
        if (FILE* f = fopen(fontPath, "rb")) {
            fclose(f);
            menuFont = io.Fonts->AddFontFromFileTTF(fontPath, 16.0f, &config, chineseRanges);
            if (menuFont) {
                loadedFontPath = fontPath;
                break;
            }
        }
    }

    if (loadedFontPath) {
        G::defaultFont = menuFont;
        G::popupFont = menuFont;
        G::espFont = io.Fonts->AddFontFromFileTTF(loadedFontPath, 14.0f, &espConfig, chineseRanges);
        G::chineseFontAvailable = true;
    } else {
        G::defaultFont = io.Fonts->AddFontDefault();
        G::popupFont = io.Fonts->AddFontFromMemoryCompressedBase85TTF(Fonts::GetRobotoFontDataTTFBase85(), 14, &config);
        G::espFont = io.Fonts->AddFontFromMemoryCompressedBase85TTF(Fonts::GetRobotoFontDataTTFBase85(), 14, &espConfig);
        G::chineseFontAvailable = false;
    }
#else
    G::defaultFont = io.Fonts->AddFontDefault();
    G::popupFont = io.Fonts->AddFontFromMemoryCompressedBase85TTF(Fonts::GetRobotoFontDataTTFBase85(), 14, &config);
    G::espFont = io.Fonts->AddFontFromMemoryCompressedBase85TTF(Fonts::GetRobotoFontDataTTFBase85(), 14, &espConfig);
#endif
    G::scalableFont = G::chineseFontAvailable ? G::defaultFont : io.Fonts->AddFontDefaultVector();

    I18N::InitializeAfterFontLoad(G::chineseFontAvailable);

    ImGui_ImplWin32_Init(hwnd);
    HookWndProc(hwnd);
}

static void SyncImGuiCursorFlag()
{
    ImGuiIO& io = ImGui::GetIO();
    if (G::showMenu)
        io.ConfigFlags &= ~ImGuiConfigFlags_NoMouseCursorChange;
    else
        io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
}

static void OnMenuToggled(bool newShowMenu)
{
    SyncImGuiCursorFlag();
    g_cursorSyncNeeded.store(true, std::memory_order_release);
    if (!newShowMenu)
    {
        CloseMenuPopups();
        g_pendingReleaseCapture.store(true, std::memory_order_release);
        if (G::windowHwnd)
            PostMessageW(G::windowHwnd, WM_NULL, 0, 0);
    }
}

static void BuildImGuiFrame()
{
    SyncImGuiCursorFlag();
    G::imguiMtx.lock(); // our WndProc adds input too
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    G::imguiMtx.unlock();

    if (const auto& displaySize = ImGui::GetIO().DisplaySize; displaySize.x > 0.0f && displaySize.y > 0.0f)
    {
        RenderWatermark();
        RenderESP();
        Codes::Render();
        RenderToast();

        // Typing a save name or choosing a new hotkey must not press hotkeys, and Delete would even unload the mod
        const bool keysInUse = ImGui::GetIO().WantTextInput || ImGui::IsChoosingHotkey();
        if (!keysInUse)
        {
            if (G::menuKey.isPressed())
            {
                G::showMenu = !G::showMenu;
                OnMenuToggled(G::showMenu);
            }
        }
        // They have to be answered first. The next save key would even change what "Save and Switch" is about.
        if (!keysInUse && !IsMenuPopupOpen())
        {
            if (G::unloadKey.isPressed())
            {
                if (G::showMenu)
                {
                    G::showMenu = false;
                    OnMenuToggled(false);
                }
                G::running = false;
            }

            Player::UpdateInput();
            ESP::UpdateInput();
            Aimbot::UpdateInput();
            Config::UpdateInput();
        }

        if (G::showMenu)
            DrawMenu();
    }

    ImGui::EndFrame();
    ImGui::Render();
}

static bool InitDx11Backend(IDXGISwapChain* pSwapChain, ID3D11Device* dev11, HWND hwnd)
{
    G::pDevice = dev11; // takes ownership of ref from GetDevice
    G::pDevice->GetImmediateContext(&G::pContext);

    ID3D11Texture2D* pBackBuffer = NULL;
    if (FAILED(pSwapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&pBackBuffer))) || !pBackBuffer)
    {
        G::pContext->Release(); G::pContext = NULL;
        G::pDevice->Release(); G::pDevice = NULL;
        return false;
    }
    HRESULT hr = G::pDevice->CreateRenderTargetView(pBackBuffer, NULL, &G::mainRenderTargetView);
    pBackBuffer->Release();
    if (FAILED(hr) || !G::mainRenderTargetView)
    {
        G::pContext->Release(); G::pContext = NULL;
        G::pDevice->Release(); G::pDevice = NULL;
        return false;
    }

    InitImGuiContextAndFonts(hwnd);
    ImGui_ImplDX11_Init(G::pDevice, G::pContext);
    ImGui_ImplDX11_CreateDeviceObjects();

    g_renderBackend = RenderBackend::D3D11;
    g_activeSwapChain = pSwapChain;
    G::initialized = true;
    g_cursorSyncNeeded.store(true, std::memory_order_release);
    il2cppi_log_write("Initialized D3D11 ImGui backend");
    return true;
}

static bool CreateDx12FrameRing()
{
    for (auto& frame : g_dx12Frames)
    {
        if (FAILED(g_dx12Device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&frame.cmdAllocator)))
            || !frame.cmdAllocator)
            return false;
        frame.fenceValue = 0;
    }
    g_dx12FrameIndex = 0;
    return true;
}

static bool InitDx12Backend(IDXGISwapChain* pSwapChain, ID3D12Device* dev12, HWND hwnd)
{
    TryHookD3D12ExecuteCommandLists(dev12);

    ID3D12CommandQueue* capturedQueue = nullptr;
    {
        std::lock_guard<std::mutex> qLock(g_dx12QueueMtx);
        if (g_dx12TargetDevice != dev12)
        {
            g_dx12TargetDevice = dev12;
            if (g_dx12CapturedQueue) { g_dx12CapturedQueue->Release(); g_dx12CapturedQueue = nullptr; }
        }
        if (g_dx12CapturedQueue)
        {
            capturedQueue = g_dx12CapturedQueue;
            capturedQueue->AddRef();
        }
    }

    if (!capturedQueue)
    {
        dev12->Release();
        return false; // Wait a frame for hkExecuteCommandLists to capture the active DIRECT queue
    }

    IDXGISwapChain3* sc3 = nullptr;
    if (FAILED(pSwapChain->QueryInterface(__uuidof(IDXGISwapChain3), reinterpret_cast<void**>(&sc3))) || !sc3)
    {
        capturedQueue->Release();
        dev12->Release();
        return false;
    }

    g_dx12Device = dev12;          // takes ownership of ref from GetDevice
    g_dx12CommandQueue = capturedQueue; // takes ownership of AddRef above
    g_renderBackend = RenderBackend::D3D12;

    bool ok = false;
    do
    {
        if (!g_dx12SrvAlloc.Create(g_dx12Device, 64))
            break;
        if (!CreateDx12BackBuffers(sc3))
            break;
        if (!CreateDx12FrameRing())
            break;
        if (FAILED(g_dx12Device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT,
            g_dx12Frames[0].cmdAllocator, nullptr, IID_PPV_ARGS(&g_dx12CmdList))) || !g_dx12CmdList)
            break;
        g_dx12CmdList->Close();

        if (FAILED(g_dx12Device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&g_dx12Fence))) || !g_dx12Fence)
            break;
        g_dx12FenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!g_dx12FenceEvent)
            break;
        g_dx12FenceValue = 0;

        InitImGuiContextAndFonts(hwnd);

        ImGui_ImplDX12_InitInfo initInfo{};
        initInfo.Device = g_dx12Device;
        initInfo.CommandQueue = g_dx12CommandQueue;
        initInfo.NumFramesInFlight = static_cast<int>(kDx12FramesInFlight);
        initInfo.RTVFormat = g_dx12RtvFormat;
        initInfo.DSVFormat = DXGI_FORMAT_UNKNOWN;
        initInfo.SrvDescriptorHeap = g_dx12SrvAlloc.heap;
        initInfo.SrvDescriptorAllocFn = [](ImGui_ImplDX12_InitInfo*, D3D12_CPU_DESCRIPTOR_HANDLE* outCpu, D3D12_GPU_DESCRIPTOR_HANDLE* outGpu) {
            g_dx12SrvAlloc.Alloc(outCpu, outGpu);
        };
        initInfo.SrvDescriptorFreeFn = [](ImGui_ImplDX12_InitInfo*, D3D12_CPU_DESCRIPTOR_HANDLE cpu, D3D12_GPU_DESCRIPTOR_HANDLE gpu) {
            g_dx12SrvAlloc.Free(cpu, gpu);
        };

        if (!ImGui_ImplDX12_Init(&initInfo))
            break;
        if (!ImGui_ImplDX12_CreateDeviceObjects())
            break;

        ok = true;
    } while (false);

    sc3->Release();

    if (!ok)
    {
        ShutdownRenderBackend();
        return false;
    }

    g_activeSwapChain = pSwapChain;
    G::initialized = true;
    g_cursorSyncNeeded.store(true, std::memory_order_release);
    il2cppi_log_write("Initialized D3D12 ImGui backend (ForgeFrameGen / DX12 bridge compatible)");
    return true;
}

// We have to draw on the swap chain's own queue, or the overlay races with the frame and flickers. The first DIRECT
// queue we saw can be another one: AMD's frame generation presents from a queue of its own. Whoever presents submits
// its last work right before, on the same thread. Returns false if the overlay can't be drawn this time.
static bool UsePresentingQueue()
{
    ID3D12CommandQueue* queue = std::exchange(s_lastDirectQueue, nullptr);
    if (!queue || queue == g_dx12CommandQueue)
        return true;

    ID3D12Device* device = nullptr;
    if (FAILED(queue->GetDevice(__uuidof(ID3D12Device), reinterpret_cast<void**>(&device))) || !device)
        return true;
    device->Release();
    if (device != g_dx12Device)
        return true;

    // Our fence and command allocators move to the other queue
    if (!WaitForDx12Fence(g_dx12FenceValue, kDx12IdleTimeoutMs))
        return false;

    // ImGui keeps uploading textures on the queue it started with, g_dx12CapturedQueue keeps that one alive
    queue->AddRef();
    g_dx12CommandQueue->Release();
    g_dx12CommandQueue = queue;
    il2cppi_log_write("The overlay now uses the queue that presents");
    return true;
}

static void RenderImGuiOnSwapChain(IDXGISwapChain* pSwapChain, UINT Flags)
{
    if (G::gameQuit || !G::running)
        return;
    if ((Flags & DXGI_PRESENT_TEST) != 0)
        return;

    DXGI_SWAP_CHAIN_DESC sd{};
    if (!IsMainGameSwapChain(pSwapChain, sd))
        return;

    EnsureThreadAttachedToIl2Cpp();

    std::lock_guard<std::mutex> lock(g_renderMtx);
    if (G::gameQuit || !G::running)
        return;

    ID3D11Device* dev11 = nullptr;
    ID3D12Device* dev12 = nullptr;

    if (SUCCEEDED(pSwapChain->GetDevice(__uuidof(ID3D11Device), reinterpret_cast<void**>(&dev11))) && dev11)
    {
        if (g_renderBackend == RenderBackend::D3D12 || (g_renderBackend == RenderBackend::D3D11 && dev11 != G::pDevice))
            ShutdownRenderBackend();

        if (!G::initialized)
        {
            if (!InitDx11Backend(pSwapChain, dev11, sd.OutputWindow))
                return;
        }
        else
        {
            dev11->Release();
            if (pSwapChain != g_activeSwapChain || G::mainRenderTargetView == NULL)
            {
                if (G::mainRenderTargetView) { G::mainRenderTargetView->Release(); G::mainRenderTargetView = NULL; }
                ID3D11Texture2D* pBackBuffer = NULL;
                if (SUCCEEDED(pSwapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&pBackBuffer))) && pBackBuffer)
                {
                    G::pDevice->CreateRenderTargetView(pBackBuffer, NULL, &G::mainRenderTargetView);
                    pBackBuffer->Release();
                }
                g_activeSwapChain = pSwapChain;
            }
        }

        if (!G::initialized || !G::mainRenderTargetView)
            return;

        ImGui_ImplDX11_NewFrame();
        BuildImGuiFrame();
        G::pContext->OMSetRenderTargets(1, &G::mainRenderTargetView, NULL);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        return;
    }

    if (SUCCEEDED(pSwapChain->GetDevice(__uuidof(ID3D12Device), reinterpret_cast<void**>(&dev12))) && dev12)
    {
        if (g_renderBackend == RenderBackend::D3D11 || (g_renderBackend == RenderBackend::D3D12 && dev12 != g_dx12Device))
            ShutdownRenderBackend();

        if (!G::initialized)
        {
            if (!InitDx12Backend(pSwapChain, dev12, sd.OutputWindow))
                return;
        }
        else
        {
            dev12->Release();
        }

        if (!G::initialized || !g_dx12Device || !g_dx12CommandQueue || !g_dx12CmdList)
            return;
        if (!UsePresentingQueue())
            return;

        IDXGISwapChain3* sc3 = nullptr;
        if (FAILED(pSwapChain->QueryInterface(__uuidof(IDXGISwapChain3), reinterpret_cast<void**>(&sc3))) || !sc3)
            return;

        if (!g_dx12BackBuffersReady || pSwapChain != g_activeSwapChain)
        {
            DXGI_FORMAT prevFmt = g_dx12RtvFormat;
            if (!CreateDx12BackBuffers(sc3))
            {
                sc3->Release();
                return;
            }
            g_activeSwapChain = pSwapChain;
            if (prevFmt != g_dx12RtvFormat)
            {
                // Format changed (e.g. HDR toggle) — reinitialize DX12 backend cleanly on next frame
                sc3->Release();
                ShutdownRenderBackend();
                return;
            }
        }

        const UINT bufIdx = sc3->GetCurrentBackBufferIndex();
        sc3->Release();
        if (bufIdx >= g_dx12BackBuffers.size())
            return;
        const Dx12BackBuffer& backBuffer = g_dx12BackBuffers[bufIdx];

        // Before building the frame: ImGui counts frames to decide when a texture is no longer in use
        Dx12FrameContext& frame = g_dx12Frames[g_dx12FrameIndex];
        if (!WaitForDx12Fence(frame.fenceValue, kDx12FrameTimeoutMs))
            return;

        ImGui_ImplDX12_NewFrame();
        BuildImGuiFrame();

        ImDrawData* drawData = ImGui::GetDrawData();
        if (!drawData || drawData->CmdLists.empty())
            return;
        // ImGui_ImplDX12_RenderDrawData would return without moving on to its next buffers
        if (drawData->DisplaySize.x <= 0.0f || drawData->DisplaySize.y <= 0.0f)
            return;

        if (FAILED(frame.cmdAllocator->Reset()))
            return;
        if (FAILED(g_dx12CmdList->Reset(frame.cmdAllocator, nullptr)))
            return;

        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
        barrier.Transition.pResource = backBuffer.resource;
        barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
        g_dx12CmdList->ResourceBarrier(1, &barrier);

        g_dx12CmdList->OMSetRenderTargets(1, &backBuffer.rtvHandle, FALSE, nullptr);
        g_dx12CmdList->SetDescriptorHeaps(1, &g_dx12SrvAlloc.heap);
        ImGui_ImplDX12_RenderDrawData(drawData, g_dx12CmdList);
        g_dx12FrameIndex = (g_dx12FrameIndex + 1) % kDx12FramesInFlight;

        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
        g_dx12CmdList->ResourceBarrier(1, &barrier);

        if (SUCCEEDED(g_dx12CmdList->Close()))
        {
            ID3D12CommandList* cmdLists[] = { g_dx12CmdList };
            if (g_oExecuteCommandLists)
                g_oExecuteCommandLists(g_dx12CommandQueue, 1, cmdLists);
            else
                g_dx12CommandQueue->ExecuteCommandLists(1, cmdLists);
            frame.fenceValue = ++g_dx12FenceValue;
            g_dx12CommandQueue->Signal(g_dx12Fence, frame.fenceValue);
        }
    }
}

void __stdcall Hooks::hkExecuteCommandLists(ID3D12CommandQueue* pQueue, UINT NumCommandLists, ID3D12CommandList* const* ppCommandLists)
{
    if (pQueue && !G::gameQuit)
    {
        // Not ImGui's texture uploads
        if (!s_inPresent && pQueue != s_lastDirectQueue && pQueue->GetDesc().Type == D3D12_COMMAND_LIST_TYPE_DIRECT)
            s_lastDirectQueue = pQueue;

        ID3D12Device* wantedDev = g_dx12TargetDevice;
        if (wantedDev != nullptr && g_dx12CapturedQueue == nullptr)
        {
            D3D12_COMMAND_QUEUE_DESC desc = pQueue->GetDesc();
            if (desc.Type == D3D12_COMMAND_LIST_TYPE_DIRECT)
            {
                ID3D12Device* qDev = nullptr;
                if (SUCCEEDED(pQueue->GetDevice(__uuidof(ID3D12Device), reinterpret_cast<void**>(&qDev))) && qDev)
                {
                    if (qDev == wantedDev)
                    {
                        std::lock_guard<std::mutex> qLock(g_dx12QueueMtx);
                        if (g_dx12CapturedQueue == nullptr && g_dx12TargetDevice == wantedDev)
                        {
                            g_dx12CapturedQueue = pQueue;
                            g_dx12CapturedQueue->AddRef();
                        }
                    }
                    qDev->Release();
                }
            }
        }
    }
    g_oExecuteCommandLists(pQueue, NumCommandLists, ppCommandLists);
}

HRESULT __stdcall Hooks::hkResizeBuffers(IDXGISwapChain* pSwapChain, UINT BufferCount, UINT Width, UINT Height, DXGI_FORMAT NewFormat, UINT SwapChainFlags)
{
    {
        std::lock_guard<std::mutex> lock(g_renderMtx);
        if (pSwapChain == g_activeSwapChain)
        {
            if (g_renderBackend == RenderBackend::D3D11)
            {
                if (G::mainRenderTargetView)
                {
                    G::mainRenderTargetView->Release();
                    G::mainRenderTargetView = NULL;
                }
            }
            else if (g_renderBackend == RenderBackend::D3D12)
            {
                ReleaseDx12BackBuffers();
            }
        }
    }
    return g_oResizeBuffers(pSwapChain, BufferCount, Width, Height, NewFormat, SwapChainFlags);
}

HRESULT __stdcall Hooks::hkPresent(IDXGISwapChain* pSwapChain, UINT SyncInterval, UINT Flags)
{
    if (!s_inPresent)
    {
        ScopedBoolFlag guard(s_inPresent, true);
        RenderImGuiOnSwapChain(pSwapChain, Flags);
    }
    return G::oPresent(pSwapChain, SyncInterval, Flags);
}

HRESULT __stdcall Hooks::hkPresent1(IDXGISwapChain1* pSwapChain, UINT SyncInterval, UINT PresentFlags, const DXGI_PRESENT_PARAMETERS* pPresentParameters)
{
    if (!s_inPresent)
    {
        ScopedBoolFlag guard(s_inPresent, true);
        RenderImGuiOnSwapChain(pSwapChain, PresentFlags);
    }
    return g_oPresent1(pSwapChain, SyncInterval, PresentFlags, pPresentParameters);
}

void Hooks::hkElevatorRide_Update(app::ElevatorRide* __this, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<void (*)(app::ElevatorRide*, MethodInfo*)>(hooks["ElevatorRide_Update"]);
    fpOFunc(__this, method);
    if (Loading::fastDrop)
        Loading::HurryElevator(__this);
}

bool Hooks::hkElevatorRide_ElevatorEnd_d_115_MoveNext(app::ElevatorRide_ElevatorEnd_d_115* __this, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<bool (*)(app::ElevatorRide_ElevatorEnd_d_115*, MethodInfo*)>(hooks["ElevatorRide_ElevatorEnd_d_115_MoveNext"]);
    if (Loading::fastDrop)
        Loading::HurryLanding(__this);
    return fpOFunc(__this, method);
}

bool Hooks::hkElevatorRide_PlayerExit_d_119_MoveNext(app::ElevatorRide_PlayerExit_d_119* __this, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<bool (*)(app::ElevatorRide_PlayerExit_d_119*, MethodInfo*)>(hooks["ElevatorRide_PlayerExit_d_119_MoveNext"]);
    const bool running = fpOFunc(__this, method);

    // With cargo it waits 4 seconds for the arm, which m_fastElevator has already moved all the way
    if (running && Loading::fastDrop && __this->fields.__4__this->fields.m_fastElevator)
        Loading::ShortenWait(__this->fields.__2__current, 0.5f);
    return running;
}

void Hooks::hkLG_Factory_Update(app::LG_Factory* __this, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<void (*)(app::LG_Factory*, MethodInfo*)>(hooks["LG_Factory_Update"]);
    Loading::BuildLevel(__this, fpOFunc, method);
}

// After the start button is pressed. Unlike the other menu coroutines, this one also fades the screen by itself.
bool Hooks::hkMainMenuGuiLayer_InjectSequence_d_63_MoveNext(app::MainMenuGuiLayer_InjectSequence_d_63* __this, MethodInfo* method)
{
    auto& fields = __this->fields;
    const bool isFading = fields.__1__state == 1 || fields.__1__state == 4 || fields.__1__state == 6;
    if (Loading::fastMenus && isFading)
        fields._timer_5__2 = fields._duration_5__3 + 1.0f;
    return RunMenuCoroutine("MainMenuGuiLayer_InjectSequence_d_63_MoveNext", __this, method);
}

void Hooks::hkCM_PageExpeditionSuccess_Update(app::CM_PageExpeditionSuccess* __this, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<void (*)(app::CM_PageExpeditionSuccess*, MethodInfo*)>(hooks["CM_PageExpeditionSuccess_Update"]);

    // When the button to leave shows up, if the game is ready for that
    if (Loading::fastMenus)
        __this->fields.m_showLobbybuttonTimer = 0.0f;
    fpOFunc(__this, method);
}

// The end of a movement is one step later. Without a duration it would already be over when this returns.
static float MenuDuration(float duration)
{
    return Loading::MenuStep::IsActive() ? (std::min)(duration, 0.01f) : duration;
}

app::IEnumerator* Hooks::hkCoroutineManager_SetActiveBlink(app::GameObject* go, float delay, bool endActive, bool destroyOnEnd, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<app::IEnumerator* (*)(app::GameObject*, float, bool, bool, MethodInfo*)>(hooks["CoroutineManager_SetActiveBlink"]);
    return fpOFunc(go, Loading::MenuStep::IsActive() ? 0.0f : delay, endActive, destroyOnEnd, method);
}

app::Coroutine* Hooks::hkCoroutineManager_RevealText(app::TextMeshPro* tmPro, float delayBefore, float delayBetween, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<app::Coroutine* (*)(app::TextMeshPro*, float, float, MethodInfo*)>(hooks["CoroutineManager_RevealText"]);

    // It adds at most one letter per frame, so that is never fast
    if (Loading::MenuStep::IsActive())
        return app::CoroutineManager_BlinkIn(tmPro, 0.0f, nullptr, nullptr);
    return fpOFunc(tmPro, delayBefore, delayBetween, method);
}

using EaseFunction = app::Coroutine* (*)(app::Transform*, app::Vector3, app::Vector3, float, app::DelEasingFunction*, app::Action*, app::CoroutineManager_DelBoolCheck*, MethodInfo*);

app::Coroutine* Hooks::hkCoroutineManager_EaseLocalPos(app::Transform* trans, app::Vector3 sourcePos, app::Vector3 targetPos, float duration, app::DelEasingFunction* ease, app::Action* onDone, app::CoroutineManager_DelBoolCheck* checkAbort, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<EaseFunction>(hooks["CoroutineManager_EaseLocalPos"]);
    return fpOFunc(trans, sourcePos, targetPos, MenuDuration(duration), ease, onDone, checkAbort, method);
}

app::Coroutine* Hooks::hkCoroutineManager_EaseLocalRot(app::Transform* trans, app::Vector3 sourceEuler, app::Vector3 targetEuler, float duration, app::DelEasingFunction* ease, app::Action* onDone, app::CoroutineManager_DelBoolCheck* checkAbort, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<EaseFunction>(hooks["CoroutineManager_EaseLocalRot"]);
    return fpOFunc(trans, sourceEuler, targetEuler, MenuDuration(duration), ease, onDone, checkAbort, method);
}

app::Coroutine* Hooks::hkCoroutineManager_EaseLocalScale(app::Transform* trans, app::Vector3 startScale, app::Vector3 targetScale, float duration, app::DelEasingFunction* ease, app::Action* onDone, app::CoroutineManager_DelBoolCheck* checkAbort, MethodInfo* method)
{
    static auto fpOFunc = reinterpret_cast<EaseFunction>(hooks["CoroutineManager_EaseLocalScale"]);
    return fpOFunc(trans, startScale, targetScale, MenuDuration(duration), ease, onDone, checkAbort, method);
}
