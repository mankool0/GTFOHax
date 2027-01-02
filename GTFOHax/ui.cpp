#include "imgui_internal.h"

#include "ui.h"
#include "InputUtil.h"
#include "menu_style.h"

/*
* Credits to: https://github.com/danielkrupinski/Osiris/blob/master/Source/imguiCustom.cpp
*/

static int lastChoosingFrame = -2;

bool ImGui::IsChoosingHotkey() noexcept
{
    return GetFrameCount() - lastChoosingFrame <= 1;
}

void ImGui::Hotkey(const char* label, KeyBind& key) noexcept
{
    const ImVec2 size(MenuStyle::Scaled(100.0f), 0.0f);
    const auto id = GetID(label);
    PushID(label);

    TextUnformatted(label);
    SameLine();

    if (GetActiveID() == id || key.isWaiting())
    {
        if (!key.isWaiting())
            key.toggleWaiting();
        lastChoosingFrame = GetFrameCount();
        PushStyleColor(ImGuiCol_Button, GetColorU32(ImGuiCol_ButtonActive));
        Button("...", size);
        PopStyleColor();

        GetCurrentContext()->ActiveIdAllowOverlap = true;
        if ((!IsItemHovered() && GetIO().MouseClicked[0]) || key.setToPressedKey())
        {
            ClearActiveID();
            key.toggleWaiting();
        }
    }
    else if (Button(key.toString(), size))
    {
        SetActiveID(id, GetCurrentWindow());
    }

    PopID();
}
