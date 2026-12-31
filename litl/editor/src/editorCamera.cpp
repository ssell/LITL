#include "editorCamera.hpp"

#include <algorithm>
#include <cmath>

#include "litl-core/logging/logging.hpp"
#include "litl-core/services/serviceProvider.hpp"
#include "litl-ecs/world.hpp"
#include "litl-engine/cameras/cameraManager.hpp"
#include "litl-engine/ecs/components/editorOnly.hpp"
#include "litl-engine/objects/camera.hpp"
#include "litl-engine/objects/objectPool.hpp"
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

    void EditorCamera::setup(ServiceProvider& services, ObjectPool& objectPool) noexcept
    {
        m_pInput = services.get<Input>().get();
        m_pWorld = services.get<World>().get();
        m_pSceneView = services.get<SceneView>().get();
        m_pCameraManager = services.get<CameraManager>().get();
        m_pObjectPool = &objectPool;
    }

    void EditorCamera::update(InputState const& input, bool isMouseFree, float dt) noexcept
    {
        // The position of the game's camera is not known until its first frame has been prepared.
        if (m_pWorld->getFrame() < 2u)
        {
            return;
        }

        if (m_pWorld->isEditMode() != m_isActive)
        {
            m_isActive ? deactivate() : activate(input);
        }

        Camera* camera = m_isActive ? m_pObjectPool->getCamera(m_camera) : nullptr;

        if (camera != nullptr)
        {
            // Which camera is the main one can be edited too.
            if (const CameraHandle mainCamera = m_pCameraManager->getMainCamera(); mainCamera.isValid())
            {
                m_gameCamera = mainCamera;
            }

            copySettings(*camera);
            fly(*camera, input, isMouseFree, dt);
        }
    }

    void EditorCamera::activate(InputState const& input) noexcept
    {
        m_isActive = true;
        m_gameCamera = m_pSceneView->getMainCameraHandle();
        m_pausedCamera = m_gameCamera;

        Camera* gameCamera = m_pObjectPool->getCamera(m_gameCamera);

        if (!m_camera.isValid())
        {
            create(gameCamera);
        }

        if (gameCamera != nullptr)
        {
            // Otherwise the scene would be drawn twice.
            m_wasGameCameraActive = gameCamera->getIsActive();
            gameCamera->setActive(false);
        }

        if (Camera* camera = m_pObjectPool->getCamera(m_camera); camera != nullptr)
        {
            camera->setActive(true);
            m_pSceneView->setMainCamera(m_camera);
            m_pCameraManager->setOverrideCamera(m_camera);
        }

        // The game may have hidden or locked the cursor.
        m_gameCursorMode = input.mouse.mode;

        if (m_gameCursorMode != CursorMode::Normal)
        {
            m_pInput->setCursorMode(CursorMode::Normal);
        }
    }

    void EditorCamera::deactivate() noexcept
    {
        m_isActive = false;
        m_isFlying = false;

        if (Camera* camera = m_pObjectPool->getCamera(m_camera); camera != nullptr)
        {
            camera->setActive(false);
        }

        m_pCameraManager->setOverrideCamera({});

        if (Camera* pausedCamera = m_pObjectPool->getCamera(m_pausedCamera); pausedCamera != nullptr)
        {
            pausedCamera->setActive(m_wasGameCameraActive);
        }

        m_pSceneView->setMainCamera(m_gameCamera);
        m_pInput->setCursorMode(m_gameCursorMode);
    }

    void EditorCamera::create(Camera const* gameCamera) noexcept
    {
        CameraDescriptor descriptor{};

        if (gameCamera != nullptr)
        {
            descriptor = gameCamera->getDescriptor();

            // Start where the camera of the game is.
            const vec3 forward = gameCamera->getForward();
            m_position = gameCamera->getWorldPosition();
            m_yaw = std::atan2(forward.x(), forward.z());
            m_pitch = std::clamp(std::asin(std::clamp(forward.y(), -1.0f, 1.0f)), -MaxPitch, MaxPitch);
        }

        descriptor.objectInfo.name = "LITL_EDITOR_Camera";
        descriptor.type = CameraType::Standard;
        descriptor.projection = CameraProjection::Perspective;
        descriptor.renderTexture = {};          // Creates its own

        m_camera = m_pObjectPool->createCamera(descriptor);
        Camera* camera = m_pObjectPool->getCamera(m_camera);

        if (camera == nullptr)
        {
            logError("Failed to create the camera of the editor.");
            return;
        }

        m_pWorld->addComponentImmediate(camera->getEntity(), EditorOnly{});
        applyPose(*camera);
    }

    void EditorCamera::copySettings(Camera& camera) const noexcept
    {
        Camera const* gameCamera = m_pObjectPool->getCamera(m_gameCamera);

        if (gameCamera == nullptr)
        {
            return;
        }

        // Every frame, as they can be edited.
        if (camera.getFeatures() != gameCamera->getFeatures())
        {
            camera.disableFeature(camera.getFeatures());
            camera.enableFeature(gameCamera->getFeatures());
        }

        if ((gameCamera->getProjection() == CameraProjection::Perspective) && (camera.getFieldOfView() != gameCamera->getFieldOfView()))
        {
            camera.setFieldOfView(gameCamera->getFieldOfView());
        }

        camera.setPostProcessSettings(gameCamera->getPostProcessSettings());
        camera.setClearColor(gameCamera->getClearColor());
        camera.setShadowsEnabled(gameCamera->getShadowsEnabled());
        camera.setShadowCascadeCount(gameCamera->getDescriptor().shadows.cascadeCount);

        if ((camera.getNear() != gameCamera->getNear()) || (camera.getFar() != gameCamera->getFar()))
        {
            camera.setClipPlanes(gameCamera->getNear(), gameCamera->getFar());
        }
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
            m_isFlying = false;
            m_pInput->setCursorMode(CursorMode::Normal);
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
