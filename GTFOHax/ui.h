#pragma once
#include "imgui.h"

class KeyBind;

namespace ImGui
{
    void Hotkey(const char* label, KeyBind& key) noexcept;
    // The next key that gets pressed is for a Hotkey button
    bool IsChoosingHotkey() noexcept;
}