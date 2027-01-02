#include "globals.h" // first: the game's types clash with macros from the standard headers
#include "menu_style.h"
#include "i18n/i18n.h"
#include <algorithm>
#include <cmath>

namespace
{
    using MenuStyle::Colors;

    constexpr int MIN_SIZE = 75, MAX_SIZE = 200, MAX_ROUNDING = 12;

    struct Theme
    {
        const char* name;
        Colors colors;
    };

    const ImVec4 BLUE(0.26f, 0.59f, 0.98f, 1.00f);
    const ImVec4 RED(0.60f, 0.24f, 0.24f, 1.00f);
    const Theme THEMES[] = {
        { "menu_theme_classic", { ImVec4(0.06f, 0.06f, 0.06f, 0.94f), ImVec4(1.00f, 1.00f, 1.00f, 1.00f), BLUE,
            ImVec4(0.16f, 0.29f, 0.48f, 0.54f), ImVec4(0.16f, 0.29f, 0.48f, 1.00f), RED } },
        { "menu_theme_gray", { ImVec4(0.15f, 0.15f, 0.15f, 1.00f), ImVec4(1.00f, 1.00f, 1.00f, 1.00f), BLUE,
            ImVec4(0.10f, 0.10f, 0.10f, 1.00f), ImVec4(0.16f, 0.29f, 0.48f, 1.00f), RED } },
        { "menu_theme_light", { ImVec4(0.94f, 0.94f, 0.94f, 1.00f), ImVec4(0.00f, 0.00f, 0.00f, 1.00f), BLUE,
            ImVec4(1.00f, 1.00f, 1.00f, 1.00f), ImVec4(0.72f, 0.82f, 0.95f, 1.00f), ImVec4(0.95f, 0.62f, 0.60f, 1.00f) } },
    };

    struct ColorSetting
    {
        const char* name;
        ImVec4 Colors::* color;
    };
    constexpr ColorSetting COLORS[] = {
        { "menu_color_background", &Colors::background }, { "menu_color_text", &Colors::text },
        { "menu_color_accent", &Colors::accent }, { "menu_color_fields", &Colors::fields },
        { "menu_color_title", &Colors::title }, { "menu_color_tab", &Colors::tab },
    };

    bool IsSame(const Colors& a, const Colors& b)
    {
        return std::all_of(std::begin(COLORS), std::end(COLORS), [&](const ColorSetting& setting) {
            return ImGui::ColorConvertFloat4ToU32(a.*setting.color) == ImGui::ColorConvertFloat4ToU32(b.*setting.color);
        });
    }

    ImVec4 Mix(const ImVec4& from, const ImVec4& to, float amount)
    {
        auto mix = [amount](float a, float b) { return a + (b - a) * amount; };
        return ImVec4(mix(from.x, to.x), mix(from.y, to.y), mix(from.z, to.z), 1.0f);
    }

    ImVec4 WithAlpha(const ImVec4& color, float alpha) { return ImVec4(color.x, color.y, color.z, alpha); }

    ImVec4 Darker(const ImVec4& color, float factor) { return ImVec4(color.x * factor, color.y * factor, color.z * factor, color.w); }

    // Adds to the saturation and the brightness
    ImVec4 Stronger(const ImVec4& color, float amount)
    {
        float h, s, v;
        ImGui::ColorConvertRGBtoHSV(color.x, color.y, color.z, h, s, v);
        ImVec4 result(0.0f, 0.0f, 0.0f, 1.0f);
        // Gray has no hue that could get stronger
        ImGui::ColorConvertHSVtoRGB(h, s > 0.0f ? (std::min)(s + amount, 1.0f) : 0.0f, (std::min)(v + amount, 1.0f), result.x, result.y, result.z);
        return result;
    }

    bool IsTextDark()
    {
        const ImVec4& text = MenuStyle::settings.colors.text;
        return 0.3f * text.x + 0.59f * text.y + 0.11f * text.z < 0.5f;
    }

    bool styleChanged = false;

    float GetScale() { return std::clamp(MenuStyle::settings.size, MIN_SIZE, MAX_SIZE) / 100.0f; }

    void ApplyColors(ImGuiStyle& style)
    {
        const auto& [background, text, accent, fields, title, tab] = MenuStyle::settings.colors;
        auto shade = [&](float amount) { return Mix(background, text, amount); };
        // For what is behind the background
        auto deeper = [&](float factor, float alpha) { return WithAlpha(IsTextDark() ? shade(0.1f) : Darker(background, factor), alpha); };
        ImGui::StyleColorsDark(&style);
        ImVec4* colors = style.Colors;
        colors[ImGuiCol_Text] = colors[ImGuiCol_InputTextCursor] = text;
        colors[ImGuiCol_TextDisabled] = shade(0.468f);
        colors[ImGuiCol_WindowBg] = background;
        colors[ImGuiCol_PopupBg] = WithAlpha(shade(0.0213f), 0.94f);
        colors[ImGuiCol_Border] = colors[ImGuiCol_Separator] = ImVec4(shade(0.394f).x, shade(0.394f).y, shade(0.468f).z, 0.5f);
        colors[ImGuiCol_FrameBg] = colors[ImGuiCol_CheckboxSelectedBg] = fields;
        colors[ImGuiCol_FrameBgHovered] = WithAlpha(accent, 0.40f);
        colors[ImGuiCol_FrameBgActive] = WithAlpha(accent, 0.67f);
        colors[ImGuiCol_TitleBg] = deeper(0.667f, 1.0f);
        colors[ImGuiCol_TitleBgActive] = title;
        colors[ImGuiCol_TitleBgCollapsed] = deeper(0.0f, 0.51f);
        colors[ImGuiCol_ScrollbarBg] = deeper(0.333f, 0.53f);
        colors[ImGuiCol_ScrollbarGrab] = shade(0.266f);
        colors[ImGuiCol_ScrollbarGrabHovered] = shade(0.372f);
        colors[ImGuiCol_ScrollbarGrabActive] = shade(0.479f);
        colors[ImGuiCol_CheckMark] = colors[ImGuiCol_SliderGrabActive] = colors[ImGuiCol_NavCursor] = WithAlpha(accent, 1.0f);
        colors[ImGuiCol_SliderGrab] = WithAlpha(Darker(accent, 0.9f), 1.0f);
        colors[ImGuiCol_Button] = WithAlpha(accent, 0.40f);
        colors[ImGuiCol_ButtonHovered] = WithAlpha(accent, 1.0f);
        colors[ImGuiCol_ButtonActive] = Stronger(accent, 0.2f);
        colors[ImGuiCol_Header] = WithAlpha(accent, 0.31f);
        colors[ImGuiCol_HeaderHovered] = WithAlpha(accent, 0.80f);
        colors[ImGuiCol_HeaderActive] = WithAlpha(accent, 1.0f);
        colors[ImGuiCol_ResizeGrip] = WithAlpha(accent, 0.20f);
        colors[ImGuiCol_ResizeGripHovered] = WithAlpha(accent, 0.67f);
        colors[ImGuiCol_ResizeGripActive] = WithAlpha(accent, 0.95f);
        colors[ImGuiCol_TableRowBgAlt] = WithAlpha(text, 0.06f);
        colors[ImGuiCol_TextSelectedBg] = WithAlpha(accent, 0.35f);
        colors[ImGuiCol_ModalWindowDimBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.55f);
    }

    void PushButtonColors(const ImVec4& normal, const ImVec4& hovered, const ImVec4& active)
    {
        ImGui::PushStyleColor(ImGuiCol_Button, normal);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, hovered);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, active);
    }

    // Dark colors, which get lighter if the text on them is dark too
    void PushStrongButton(const ImVec4& normal, const ImVec4& hovered, const ImVec4& active)
    {
        const float light = IsTextDark() ? 0.4f : 0.0f;
        const ImVec4 white(1.0f, 1.0f, 1.0f, 1.0f);
        PushButtonColors(Mix(normal, white, light), Mix(hovered, white, light), Mix(active, white, light));
    }
}

namespace MenuStyle
{
    Settings settings{ THEMES[0].colors, 100, 0 };
    int revision = 0;

    void Apply()
    {
        ImGuiStyle style;
        const float rounding = (float)std::clamp(settings.rounding, 0, MAX_ROUNDING);
        style.WindowRounding = style.PopupRounding = style.ChildRounding = rounding;
        style.FrameRounding = style.GrabRounding = std::round(rounding / 2);
        style.ScaleAllSizes(GetScale());
        ApplyColors(style);

        // The rest of it belongs to ImGui, like the current font
        ImGuiStyle& current = ImGui::GetStyle();
        style.FontSizeBase = current.FontSizeBase;
        style._NextFrameFontSizeBase = current._NextFrameFontSizeBase;
        current = style;
        styleChanged = false;
    }

    float Scaled(float length) { return std::round(length * GetScale()); }

    void Push()
    {
        if (styleChanged)
            Apply();
        // The normal font only looks sharp at its own size
        const float scale = GetScale();
        ImGui::PushFont(scale == 1.0f ? G::defaultFont : G::scalableFont, std::round(G::defaultFont->LegacySize * scale));
    }

    void Pop() { ImGui::PopFont(); }

    ImU32 SecondaryText() { return ImGui::ColorConvertFloat4ToU32(Mix(settings.colors.background, settings.colors.text, 0.73f)); }

    ImU32 TextColor(ImU32 color)
    {
        if (!IsTextDark())
            return color;
        return ImGui::ColorConvertFloat4ToU32(Mix(ImGui::ColorConvertU32ToFloat4(color), ImVec4(0.0f, 0.0f, 0.0f, 1.0f), 0.45f));
    }

    void PushPrimaryButton()
    {
        const ImVec4& accent = settings.colors.accent;
        PushStrongButton(Darker(accent, 0.67f), Darker(accent, 0.80f), Darker(accent, 0.56f));
    }

    void PushSecondaryButton()
    {
        const ImVec4& text = settings.colors.text;
        PushButtonColors(WithAlpha(text, 0.10f), WithAlpha(text, 0.18f), WithAlpha(text, 0.235f));
    }

    void PushDestructiveButton()
    {
        PushStrongButton(ImVec4(0.60f, 0.24f, 0.24f, 1.0f), ImVec4(0.70f, 0.28f, 0.28f, 1.0f), ImVec4(0.50f, 0.19f, 0.19f, 1.0f));
    }

    void PushTabButton()
    {
        const ImVec4& tab = settings.colors.tab;
        PushButtonColors(tab, Stronger(tab, 0.1f), Stronger(tab, 0.2f));
    }

    void RenderSettings()
    {
        static bool unsaved = false;
        bool changed = false;
        const float width = Scaled(220.0f);

        const auto theme = std::find_if(std::begin(THEMES), std::end(THEMES), [](const Theme& theme) { return IsSame(theme.colors, settings.colors); });
        ImGui::SetNextItemWidth(width);
        if (ImGui::BeginCombo(I18N::T("menu_theme"), I18N::T(theme != std::end(THEMES) ? theme->name : "menu_theme_custom")))
        {
            for (const Theme& choice : THEMES)
                if (ImGui::Selectable(I18N::T(choice.name), &choice == theme))
                {
                    settings.colors = choice.colors;
                    changed = true;
                }
            ImGui::EndCombo();
        }

        if (ImGui::BeginTable("Colors", 3, ImGuiTableFlags_SizingFixedSame))
        {
            for (const auto& [name, color] : COLORS)
            {
                ImGui::TableNextColumn();
                // The others have a fixed opacity
                const bool hasAlpha = color == &Colors::background || color == &Colors::fields;
                changed |= ImGui::ColorEdit4(I18N::T(name), &(settings.colors.*color).x,
                    ImGuiColorEditFlags_NoInputs | (hasAlpha ? ImGuiColorEditFlags_AlphaBar : ImGuiColorEditFlags_NoAlpha));
            }
            ImGui::EndTable();
        }

        // Only used when it's let go: it would move the slider away from the mouse
        static int size = 0;
        static bool choosingSize = false;
        if (!choosingSize)
            size = settings.size;
        ImGui::SetNextItemWidth(width);
        ImGui::SliderInt(I18N::T("menu_size"), &size, MIN_SIZE, MAX_SIZE, "%d%%", ImGuiSliderFlags_AlwaysClamp);
        choosingSize = ImGui::IsItemActive();
        if (!choosingSize && size != settings.size)
        {
            settings.size = size;
            changed = true;
        }

        ImGui::SetNextItemWidth(width);
        changed |= ImGui::SliderInt(I18N::T("menu_rounding"), &settings.rounding, 0, MAX_ROUNDING, "%d", ImGuiSliderFlags_AlwaysClamp);

        if (ImGui::Button(I18N::T("menu_style_reset")))
        {
            settings = { THEMES[0].colors, 100, 0 };
            changed = true;
        }

        // The window is half done, so the next frame starts with the new style
        styleChanged |= changed;
        unsaved |= changed;
        // Not for every step while a color is being dragged
        if (unsaved && !ImGui::IsAnyItemActive())
        {
            unsaved = false;
            revision++;
        }
    }
}
