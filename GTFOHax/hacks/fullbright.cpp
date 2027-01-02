#include "fullbright.h"
#include "player.h"
#include <cmath>

// A lamp on the camera is bright up close, dark far away, and makes everything look flat. Instead, this sets two inputs
// of the game's own lighting that don't depend on the distance:
// - The ambient light, which the game keeps in volume textures. It fills the shadows, and metal needs it as reflection.
// - The main light, which is the sun of outdoor areas and off everywhere else. It comes from above the player's right
//   shoulder and has no shadows. It shows the shape of things.
namespace FullBright
{
    // For an intensity of 1. The game adapts to the light, so what counts is how these compare to its own lamps.
    constexpr float AMBIENT = 0.1f;
    constexpr float AMBIENT_OUTDOORS = 0.035f; // the sun does most of the work there
    constexpr float MAIN_LIGHT = 2.33f;

    constexpr float DEGREES = 3.14159265f / 180.0f;
    constexpr float MAIN_LIGHT_PITCH = 30.0f * DEGREES;
    constexpr float MAIN_LIGHT_YAW = 20.0f * DEGREES;

    static uint32_t s_textureHandle = 0;
    static bool s_ambientAdded = false;
    static bool s_mainLightAdded = false;

    static int32_t PropertyId(const char* name)
    {
        return app::Shader_PropertyToID(reinterpret_cast<app::String*>(il2cpp_string_new(name)), nullptr);
    }

    static int32_t IndirectVolumeId() { static const int32_t id = PropertyId("_IndirectVolume"); return id; }
    static int32_t ReflectionVolumeId() { static const int32_t id = PropertyId("_ReflectionVolume"); return id; }
    static int32_t MainLightEnabledId() { static const int32_t id = PropertyId("_MainLightEnabled"); return id; }
    static int32_t MainLightColorId() { static const int32_t id = PropertyId("_MainLightColor"); return id; }
    static int32_t MainLightDirId() { static const int32_t id = PropertyId("_MainLightDir"); return id; }
    static int32_t CascadedThicknessId() { static const int32_t id = PropertyId("_CascadedThickness"); return id; }

    static app::Color LightColor(float strength)
    {
        strength *= Player::fullBrightIntensity;
        const auto& color = Player::fullBrightColor;
        return { color.x * strength, color.y * strength, color.z * strength, 1.0f };
    }

    static app::Texture3D* FindTexture()
    {
        if (!s_textureHandle)
            return nullptr;
        auto* texture = reinterpret_cast<app::Texture3D*>(il2cpp_gchandle_get_target(s_textureHandle));
        return app::Object_1_op_Implicit(reinterpret_cast<app::Object_1*>(texture), nullptr) ? texture : nullptr;
    }

    static void DestroyTexture()
    {
        if (!s_textureHandle)
            return;
        if (auto* texture = FindTexture())
            app::Object_1_Destroy_1(reinterpret_cast<app::Object_1*>(texture), nullptr);
        il2cpp_gchandle_free(s_textureHandle);
        s_textureHandle = 0;
    }

    static app::Texture3D* CreateTexture()
    {
        DestroyTexture();
        const auto* image = il2cpp_assembly_get_image(
            il2cpp_domain_assembly_open(il2cpp_domain_get(), "UnityEngine.CoreModule"));
        auto* textureClass = il2cpp_class_from_name(image, "UnityEngine", "Texture3D");
        if (!textureClass)
            return nullptr;

        auto* object = il2cpp_object_new(textureClass);
        s_textureHandle = il2cpp_gchandle_new(object, false);
        auto* texture = reinterpret_cast<app::Texture3D*>(object);
        app::Texture3D__ctor_4(texture, 1, 1, 1, app::TextureFormat__Enum::RGBAHalf, false, nullptr);
        app::Object_1_set_hideFlags(reinterpret_cast<app::Object_1*>(texture), app::HideFlags__Enum::HideAndDontSave,
            nullptr);
        return texture;
    }

    // One pixel, because the ambient light is the same everywhere
    static app::Texture3D* AmbientTexture(float strength)
    {
        static app::Color current{};
        auto* texture = FindTexture();
        const bool created = !texture;
        if (created && !(texture = CreateTexture()))
            return nullptr;

        const app::Color color = LightColor(strength);
        if (created || color.r != current.r || color.g != current.g || color.b != current.b)
        {
            app::Texture3D_SetPixel(texture, 0, 0, 0, color, nullptr);
            app::Texture3D_Apply_1(texture, nullptr);
            current = color;
        }
        return texture;
    }

    // Points towards the light. Moves with the camera, so what the player looks at is never lit from behind.
    static app::Vector4 MainLightDirection(app::Camera* camera)
    {
        const app::Vector3 local{ std::sin(MAIN_LIGHT_YAW) * std::cos(MAIN_LIGHT_PITCH), std::sin(MAIN_LIGHT_PITCH),
            std::cos(MAIN_LIGHT_YAW) * std::cos(MAIN_LIGHT_PITCH) };
        // The rows of this matrix are the camera's right, up and back
        const app::Matrix4x4 view = app::Camera_get_worldToCameraMatrix(camera, nullptr);
        return { view.m00 * local.x + view.m10 * local.y + view.m20 * local.z,
            view.m01 * local.x + view.m11 * local.y + view.m21 * local.z,
            view.m02 * local.x + view.m12 * local.y + view.m22 * local.z, 0.0f };
    }

    void AddLight(app::PreLitVolume* volume, app::CommandBuffer* commands)
    {
        const bool outdoors = app::ExteriorCamera_get_GlobalSwitch(nullptr);
        if (auto* texture = AmbientTexture(outdoors ? AMBIENT_OUTDOORS : AMBIENT))
        {
            const auto identifier = app::RenderTargetIdentifier_op_Implicit_2(
                reinterpret_cast<app::Texture*>(texture), nullptr);
            app::CommandBuffer_SetGlobalTexture_1(commands, IndirectVolumeId(), identifier, nullptr);
            app::CommandBuffer_SetGlobalTexture_1(commands, ReflectionVolumeId(), identifier, nullptr);
            s_ambientAdded = true;
        }

        // Here the main light is the sun, which looks better than ours
        if (outdoors)
            return;

        const app::Color color = LightColor(MAIN_LIGHT);
        app::CommandBuffer_SetGlobalFloat(commands, MainLightEnabledId(), 1.0f, nullptr);
        app::CommandBuffer_SetGlobalVector(commands, MainLightColorId(), { color.r, color.g, color.b, 1.0f }, nullptr);
        app::CommandBuffer_SetGlobalVector(commands, MainLightDirId(), MainLightDirection(volume->fields.m_camera),
            nullptr);
        app::CommandBuffer_SetGlobalVector(commands, CascadedThicknessId(), {}, nullptr); // no shadows
        s_mainLightAdded = true;
    }

    void AfterRender(app::PreLitVolume* volume)
    {
        // The game doesn't set these again in the lobby, where they would light the players
        if (s_ambientAdded)
        {
            app::Shader_SetGlobalTexture_1(IndirectVolumeId(),
                volume ? reinterpret_cast<app::Texture*>(volume->fields.m_indirectVolume) : nullptr, nullptr);
            app::Shader_SetGlobalTexture_1(ReflectionVolumeId(),
                volume ? reinterpret_cast<app::Texture*>(volume->fields.m_reflectionVolume) : nullptr, nullptr);
        }
        else
        {
            DestroyTexture();
        }

        // The same as what the game does when its sun goes off. If it is on, the game sets all of this every frame.
        if (s_mainLightAdded)
        {
            app::Shader_SetGlobalFloat_1(MainLightEnabledId(), 0.0f, nullptr);
            app::Shader_SetGlobalVector_1(MainLightColorId(), { 0.0f, 0.0f, 0.0f, 1.0f }, nullptr);
        }

        s_ambientAdded = false;
        s_mainLightAdded = false;
    }
}
