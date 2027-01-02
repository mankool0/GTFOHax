#pragma once
#include "imgui.h"

// How the menu looks, chosen in the Misc tab. It's the same for all saves. Only the render thread uses this, after
// Config::Load.
namespace MenuStyle
{
    // Everything else is a shade of one of these
    struct Colors
    {
        ImVec4 background;
        ImVec4 text;
        ImVec4 accent; // buttons, headers, check marks and whatever the mouse is on
        ImVec4 fields; // checkboxes, sliders and text boxes
        ImVec4 title;
        ImVec4 tab; // the open one
    };

    struct Settings
    {
        Colors colors;
        int size; // percent
        int rounding; // of the windows, in pixels
    };

    extern Settings settings;
    extern int revision; // goes up when there is something to save

    // Use the settings. Needed after creating the ImGui context and after changing them.
    void Apply();

    // Converts a length that was chosen for the normal size
    float Scaled(float length);

    // The fonts and sizes of the menu, for everything between these two
    void Push();
    void Pop();

    ImU32 SecondaryText();
    // Makes the color of a warning readable on a light background
    ImU32 TextColor(ImU32 color);

    // The colors of a button, remove them with PopStyleColor(3)
    void PushPrimaryButton();
    void PushSecondaryButton();
    void PushDestructiveButton();
    void PushTabButton();

    void RenderSettings();
}
