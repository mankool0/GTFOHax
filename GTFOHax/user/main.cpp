// Generated C++ file by Il2CppInspector - http://www.djkaty.com - https://github.com/djkaty
// Custom injected code entry point
#include "pch-il2cpp.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <iostream>
#include <vector>
#include "helpers.h"
#include "hooks.h"
#include "hacks/esp.h"
#include "hacks/enemy.h"
#include "config/config.h"
#include "i18n/i18n.h"


// Set the name of your log file here
extern const LPCWSTR LOG_FILE = L"GTFOHax.log";


// Custom injected code entry point
void Run()
{
    // Initialize thread data - DO NOT REMOVE
    il2cpp_thread_attach(il2cpp_domain_get());

    // If you would like to write to a log file, specify the name above and use il2cppi_log_write()
    // il2cppi_log_write("Startup");

    // If you would like to output to a new console window, use il2cppi_new_console() to open one and redirect stdout
    //il2cppi_new_console();

    // Initialize i18n system
    I18N::Initialize();

    // The hooks come last: from then on the game's threads use everything set up here
    ESP::Init();
    Config::Load();
    Hooks::InitHooks();

    while (G::running)
        std::this_thread::sleep_for(std::chrono::milliseconds(200));

    // The hooks undo Full Bright, No Fog and the scan changes in the next frame
    if (!G::gameQuit)
        std::this_thread::sleep_for(std::chrono::milliseconds(200));

    Enemy::StopRefreshThread();
    Hooks::RemoveHooks();

    CloseHandle(G::runThread);
    if (G::gameQuit)
        return;
    if (Hooks::WaitForWndProcExit(5000))
        FreeLibraryAndExitThread(G::hModule, 0);
    il2cppi_log_write("The game window is still busy, leaving the DLL loaded");
}