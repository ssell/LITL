#include <algorithm>
#include <cmath>

#include "litl-editor/editorCamera.hpp"
#include "litl-core/logging/logging.hpp"
#include "litl-core/services/serviceProvider.hpp"
#include "litl-ecs/world.hpp"
#include "litl-engine/constants.hpp"
#include "litl-engine/ecs/components/editorOnly.hpp"
#include "litl-engine/objects/camera.hpp"
#include "litl-engine/objects/objectPool.hpp"
#include "litl-engine/render/renderManager.hpp"
#include "litl-engine/scene/sceneView.hpp"

namespace litl::editor
{
    namespace
    {
        constexpr float RadiansPerPixel = 0.0025f;
        constexpr float MaxPitch = degreesToRadians(89.0f);         // Straight up or down has no defined "up" direction
        constexpr float FastMultiplier = 4.0f;
        constexpr float SpeedPerScroll = 1.2f;
        constexpr float MinSpeed = 0.1f;
        constexpr float MaxSpeed = 500.0f;
        constexpr float MaxDeltaTime = 0.1f;                        // So that a long frame does not turn into a long jump
    }

    void EditorCamera::setup(ServiceProvider& services, RenderManager& renderManager, ObjectPool& objectPool) noexcept
    {
        m_pInput = services.get<Input>().get();
        m_pWorld = services.get<World>().get();
        m_pSceneView = services.get<SceneView>().get();
        m_pRenderManager = &renderManager;
        m_pObjectPool = &objectPool;
    }

    void EditorCamera::update(InputState const& input, bool isMouseFree, float dt) noexcept
    {
        // The position of the game's camera is not known until its first frame has been prepared.
        if (m_pWorld->getFrame() < 2u)
        {
            return;
        }

        const Camera* gameCamera = m_pSceneView->getMainCamera();

        if (!m_isCreated)
        {
            m_isCreated = true;
            create(gameCamera);
        }

        if (Camera* camera = m_pObjectPool->getCamera(m_camera); camera != nullptr)
        {
            copyExposure(*camera, gameCamera);
            fly(*camera, input, isMouseFree, dt);
        }
    }

    void EditorCamera::stopFlying() noexcept
    {
        if (m_isFlying)
        {
            m_isFlying = false;
            m_pInput->setCursorMode(CursorMode::Normal);
        }
    }

    void EditorCamera::create(Camera const* gameCamera) noexcept
    {
        CameraDescriptor descriptor{
            .objectInfo = ObjectDescriptor{ .name = "LITL_EDITOR_Camera" },
            .output = RenderOutput::Editor,
            .clearColor = color{ 0.05f, 0.05f, 0.05f, 1.0f },
            .zNear = 0.1f,
            .zFar = 10000.0f,
            .priority = 0u,                     // Only matters if there are more than constants::MaxSceneCameras, as the last ones are then not drawn
            .shadows = CameraShadowSettings{ .enabled = true, .cascadeCount = constants::MaxShadowCascades }
        };

        if (gameCamera != nullptr)
        {
            // Start where the camera of the game is.
            const vec3 forward = gameCamera->getForward();
            m_position = gameCamera->getWorldPosition();
            m_yaw = std::atan2(forward.x(), forward.z());
            m_pitch = std::clamp(std::asin(std::clamp(forward.y(), -1.0f, 1.0f)), -MaxPitch, MaxPitch);
        }

        m_camera = m_pObjectPool->createCamera(descriptor);
        Camera* camera = m_pObjectPool->getCamera(m_camera);

        if (camera == nullptr)
        {
            logError("Failed to create the camera of the editor.");
            return;
        }

        camera->enableFeature(CameraFeatureFlagBits::Deferred);
        m_pWorld->addComponentImmediate(camera->getEntity(), EditorOnly{});
        applyPose(*camera);
    }

    void EditorCamera::copyExposure(Camera& camera, Camera const* gameCamera) const noexcept
    {
        PostProcessSettings settings{ .toneMapper = ToneMapper::ACES };

        if (gameCamera != nullptr)
        {
            settings.ev100 = m_pRenderManager->getPostProcessSettings(*gameCamera).ev100;       // Every frame, as it can be edited
        }

        camera.setPostProcessSettings(settings);
    }

    void EditorCamera::fly(Camera& camera, InputState const& input, bool isMouseFree, float dt) noexcept
    {
        constexpr auto rightButton = static_cast<uint32_t>(MouseButton::Right);

        if (!m_isFlying)
        {
            if (isMouseFree && input.mouse.pressed[rightButton] && input.mouse.down[rightButton] && input.mouse.position.inWindow)
            {
                m_isFlying = true;
                m_lastMousePosition = input.mouse.position.xy;
                m_pInput->setCursorMode(CursorMode::Disabled);      // Hides the cursor, and lets it move without limits
            }

            return;
        }

        if (!input.mouse.down[rightButton])
        {
            stopFlying();
            return;
        }

        const vec2 mouseDelta = input.mouse.position.xy - m_lastMousePosition;
        m_lastMousePosition = input.mouse.position.xy;

        m_yaw = std::remainder(m_yaw + (mouseDelta.x() * RadiansPerPixel), degreesToRadians(360.0f));
        m_pitch = std::clamp(m_pitch - (mouseDelta.y() * RadiansPerPixel), -MaxPitch, MaxPitch);
        m_speed = std::clamp(m_speed * std::pow(SpeedPerScroll, input.mouse.scroll.y()), MinSpeed, MaxSpeed);

        const auto axis = [&input](Key positive, Key negative) -> float
            {
                return static_cast<float>(input.keyboard.down[static_cast<uint32_t>(positive)]) - static_cast<float>(input.keyboard.down[static_cast<uint32_t>(negative)]);
            };

        const vec3 right{ std::cos(m_yaw), 0.0f, -std::sin(m_yaw) };
        const vec3 direction = (getForward() * axis(Key::W, Key::S)) + (right * axis(Key::D, Key::A)) + (vec3::up() * axis(Key::E, Key::Q));

        const bool isFast = input.keyboard.down[static_cast<uint32_t>(Key::LeftShift)] || input.keyboard.down[static_cast<uint32_t>(Key::RightShift)];
        const float distance = m_speed * (isFast ? FastMultiplier : 1.0f) * (std::min)(dt, MaxDeltaTime);

        m_position = m_position + (direction.normalizedSafe() * distance);

        applyPose(camera);
    }

    void EditorCamera::applyPose(Camera& camera) const noexcept
    {
        camera.setWorldPosition(m_position);
        camera.lookToward(getForward(), vec3::up());
    }

    vec3 EditorCamera::getForward() const noexcept
    {
        return vec3{ std::sin(m_yaw) * std::cos(m_pitch), std::sin(m_pitch), std::cos(m_yaw) * std::cos(m_pitch) };
    }
}
