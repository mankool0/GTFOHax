#include "freecam.h"
#include "../config/config.h"
#include "../utils/math.h"
#include <algorithm>
#include <atomic>
#include <cmath>

namespace FreeCam
{
    KeyBindToggle toggleKey = KeyBindToggle(KeyBind::KeyCode::NONE);
    float speed = 10.0f;

    static constexpr float RUN_FACTOR = 3.0f;
    // The player's controls only work in this state of the game. It is never in this one, so they don't.
    static constexpr app::eFocusState__Enum NO_CONTROLS = app::eFocusState__Enum::Freeflight;

    static std::atomic<bool> available = false;
    static std::atomic<bool> flying = false;
    static app::Vector3 position;
    static float yaw = 0.0f;
    static float pitch = 0.0f;
    static app::LocalPlayerAgent* player = nullptr;
    static app::SNet_Player* host = nullptr;
    static app::eDimensionIndex__Enum dimension;
    static app::eFocusState__Enum playerControls;
    static app::C_Node* room = nullptr;

    // What Render changed until AfterRender
    static app::FPSCamera* movedCamera = nullptr;
    static app::Vector3 cameraPosition;
    static app::Quaternion cameraRotation;
    static int32_t cameraLayers = 0;
    static app::PlayerFPSBody* hiddenHands = nullptr;

    template <typename T>
    static bool Exists(T* object)
    {
        return object && app::Object_1_op_Implicit(reinterpret_cast<app::Object_1*>(object), NULL);
    }

    void UpdateInput()
    {
        if (available)
            Config::HandleToggle(toggleKey, "player_free_camera");
        else
            toggleKey.toggledOn = false; // so that it doesn't start by itself later
    }

    bool IsFlying()
    {
        return flying;
    }

    app::Vector3 GetViewerPosition()
    {
        return flying ? position : G::localPlayer->fields.m_goodPosition;
    }

    app::Vector3 GetViewerEyePosition()
    {
        return flying ? position : G::localPlayer->fields.m_eyePosition;
    }

    static bool IsAvailable(const app::LocalPlayerAgent* owner)
    {
        if (!G::running || !G::inLevel || !owner->fields._.Locomotion)
            return false;
        // Not on a ladder or at a terminal, in the elevator, while grabbed or when down
        switch (owner->fields._.Locomotion->fields.m_currentStateEnum)
        {
        case app::PlayerLocomotion_PLOC_State__Enum::Stand:
        case app::PlayerLocomotion_PLOC_State__Enum::Crouch:
        case app::PlayerLocomotion_PLOC_State__Enum::Run:
        case app::PlayerLocomotion_PLOC_State__Enum::Jump:
        case app::PlayerLocomotion_PLOC_State__Enum::Fall:
        case app::PlayerLocomotion_PLOC_State__Enum::Land:
            break;
        default:
            return false;
        }
        // The menus only interrupt the flight
        switch (app::FocusStateManager_get_CurrentState(NULL))
        {
        case app::eFocusState__Enum::FPS:
        case app::eFocusState__Enum::FPS_TypingInChat:
        case app::eFocusState__Enum::FPS_CommunicationDialog:
        case app::eFocusState__Enum::Map:
        case app::eFocusState__Enum::MainMenu:
        case app::eFocusState__Enum::GlobalPopupMessage:
            return true;
        default:
            return false;
        }
    }

    static float GetAxis(app::InputAction__Enum action)
    {
        return app::InputMapper_DelGetAxis_Invoke((*app::InputMapper__TypeInfo)->static_fields->GetAxis, action, app::eFocusState__Enum::FPS, NULL);
    }

    static bool IsHeld(app::InputAction__Enum action)
    {
        return app::InputMapper_DelGetButton_Invoke((*app::InputMapper__TypeInfo)->static_fields->GetButton, action, app::eFocusState__Enum::FPS, NULL);
    }

    // The player's own model has no head and arms, because they would be in the way of the view
    static void ShowWholeBody(bool show)
    {
        app::PlayerSyncModelData* model = player->fields._._PlayerSyncModel_k__BackingField;
        if (!Exists(model))
            return;
        app::PlayerSyncModelData_SetHeadVisible(model, show, false, NULL);
        app::PlayerSyncModelData_SetArmsVisible(model, show, false, NULL);
    }

    static bool AreShown(const app::PlayerFPSBody* hands)
    {
        app::GameObject__Array* models = hands->fields.m_gfxArms;
        for (uint32_t i = 0; models && i < models->max_length; i++)
        {
            // The list also has the clothes that were replaced, which don't exist anymore
            if (Exists(models->vector[i]) && app::GameObject_get_activeSelf(models->vector[i], NULL))
                return true;
        }
        return false;
    }

    static void Start(app::FPSCamera* camera)
    {
        player = camera->fields.m_owner;
        dimension = player->fields._._.m_dimensionIndex;
        host = app::SNet_get_Master(NULL);
        playerControls = player->fields._InputFilter_k__BackingField;
        app::Transform* transform = app::Component_1_get_transform(reinterpret_cast<app::Component_1*>(camera), NULL);
        position = app::Transform_get_position(transform, NULL);
        const app::Vector3 angles = app::Transform_get_eulerAngles(transform, NULL);
        yaw = angles.y;
        pitch = angles.x > 180.0f ? angles.x - 360.0f : angles.x;
        room = nullptr;
        ShowWholeBody(true);
        flying = true;
    }

    void Stop()
    {
        toggleKey.toggledOn = false;
        available = false;
        if (!flying)
            return;
        flying = false;
        if (Exists(player))
        {
            if (player->fields._InputFilter_k__BackingField == NO_CONTROLS)
                player->fields._InputFilter_k__BackingField = playerControls;
            ShowWholeBody(false);
        }
        player = nullptr;
    }

    static void Move()
    {
        if (G::showMenu)
            return;
        const float yawRad = static_cast<float>(ANG_RAD(yaw)), pitchRad = static_cast<float>(ANG_RAD(pitch));
        const float right = GetAxis(app::InputAction__Enum::MoveHorizontal);
        const float forward = GetAxis(app::InputAction__Enum::MoveVertical);
        const float up = static_cast<float>(IsHeld(app::InputAction__Enum::Jump)) - static_cast<float>(IsHeld(app::InputAction__Enum::Crouch));
        app::Vector3 direction = {
            forward * sinf(yawRad) * cosf(pitchRad) + right * cosf(yawRad),
            up - forward * sinf(pitchRad),
            forward * cosf(yawRad) * cosf(pitchRad) - right * sinf(yawRad),
        };
        const float length = sqrtf(Math::DotProduct(direction, direction));
        if (length < 0.01f)
            return;
        const float distance = speed * (IsHeld(app::InputAction__Enum::Run) ? RUN_FACTOR : 1.0f) * app::Time_get_deltaTime(NULL) / (std::max)(length, 1.0f);
        position = { position.x + direction.x * distance, position.y + direction.y * distance, position.z + direction.z * distance };
    }

    void Update(app::FPSCamera* camera, void (*update)(app::FPSCamera*, MethodInfo*), MethodInfo* method)
    {
        AfterRender(movedCamera); // in case it stopped rendering in between

        app::LocalPlayerAgent* owner = camera->fields.m_owner;
        available = Exists(owner) && IsAvailable(owner);
        if (flying && (!available || !toggleKey.isToggled() || owner != player || owner->fields._._.m_dimensionIndex != dimension
            || app::SNet_get_Master(NULL) != host))
            Stop();
        // Taking away the controls releases what is held, and a charged hammer would strike
        else if (!flying && available && toggleKey.isToggled() && !IsHeld(app::InputAction__Enum::Fire))
            Start(camera);

        if (!flying)
            return update(camera, method);

        if (player->fields._InputFilter_k__BackingField != NO_CONTROLS)
        {
            playerControls = player->fields._InputFilter_k__BackingField;
            player->fields._InputFilter_k__BackingField = NO_CONTROLS;
        }

        // Let the game turn our view instead of the player's, with all settings of the mouse and the gamepad
        app::LookCameraController__Fields& look = camera->fields._;
        std::swap(look.m_yaw, yaw);
        std::swap(look.m_pitch, pitch);
        update(camera, method);
        std::swap(look.m_yaw, yaw);
        std::swap(look.m_pitch, pitch);
        Move();
    }

    void Render(app::FPSCamera* camera, void (*prepare)(app::FPSCamera*, MethodInfo*), MethodInfo* method)
    {
        app::C_Camera* culling = camera->fields.m_cullingCamera;
        if (!flying || camera->fields.m_owner != player || !culling || !culling->fields.m_cullAgent || !player->fields._.Inventory)
            return prepare(camera, method);

        app::Camera* lens = camera->fields._._.m_camera;
        app::Transform* transform = app::Component_1_get_transform(reinterpret_cast<app::Component_1*>(camera), NULL);
        cameraPosition = app::Transform_get_localPosition(transform, NULL);
        cameraRotation = app::Transform_get_localRotation(transform, NULL);
        cameraLayers = app::Camera_get_cullingMask(lens, NULL);
        movedCamera = camera;

        app::FPSCamera_OverridePositionAndRotation(camera, position, app::Quaternion_Euler(pitch, yaw, 0.0f, NULL), NULL);
        // Without the weapon and the player's hands. The hands are not on the weapon's layer.
        app::Camera_set_cullingMask(lens, cameraLayers & ~(1 << (*app::LayerManager__TypeInfo)->static_fields->LAYER_FIRST_PERSON_ITEM), NULL);
        app::FirstPersonItemHolder* holder = player->fields.m_FPItemHolder;
        app::PlayerFPSBody* hands = holder ? holder->fields._FPSArms_k__BackingField : nullptr;
        if (Exists(hands) && AreShown(hands))
        {
            app::PlayerFPSBody_SetVisible(hands, false, NULL);
            hiddenHands = hands;
        }

        // The game draws what can be seen from the player's room, so move the player there meanwhile. Inside a wall, stay
        // with the last room. The flashlight stays with the body: the game would aim it with this camera.
        app::AIG_CourseNode* node = nullptr;
        if (app::AIG_CourseNode_TryGetCourseNode(dimension, position, 0.0f, &node, NULL) && node && node->fields.m_cullNode)
            room = node->fields.m_cullNode;
        app::C_Node*& playerRoom = culling->fields.m_cullAgent->fields.CurrentNode;
        app::C_LightDynamic*& flashlight = player->fields._.Inventory->fields.m_flashlightCLight;
        app::C_Node* const oldRoom = playerRoom;
        app::C_LightDynamic* const oldFlashlight = flashlight;
        if (room)
            playerRoom = room;
        flashlight = nullptr;
        prepare(camera, method);
        playerRoom = oldRoom;
        flashlight = oldFlashlight;
    }

    void AfterRender(app::FPSCamera* camera)
    {
        if (!camera || camera != movedCamera)
            return;
        movedCamera = nullptr;
        if (Exists(hiddenHands))
            app::PlayerFPSBody_SetVisible(hiddenHands, true, NULL);
        hiddenHands = nullptr;
        if (!Exists(camera))
            return;
        app::Camera* lens = camera->fields._._.m_camera;
        app::Transform* transform = app::Component_1_get_transform(reinterpret_cast<app::Component_1*>(camera), NULL);
        camera->fields.m_prevV = app::Camera_get_worldToCameraMatrix(lens, NULL); // the game compares the next picture with this one
        app::Transform_set_localPosition(transform, cameraPosition, NULL);
        app::Transform_set_localRotation(transform, cameraRotation, NULL);
        app::Camera_set_cullingMask(lens, cameraLayers, NULL);
    }
}
