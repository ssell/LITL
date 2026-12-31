#ifndef LITL_EDITOR_EDITOR_CAMERA_H__
#define LITL_EDITOR_EDITOR_CAMERA_H__

#include "litl-core/math/types.hpp"
#include "litl-engine/objects/objectHandles.hpp"
#include "litl-platform/input/input.hpp"

namespace litl
{
    class Camera;
    class CameraManager;
    class ObjectPool;
    class SceneView;
    class ServiceProvider;
    class World;
}

namespace litl::editor
{
    /// <summary>
    /// The camera that is used while the scene is being edited. The main camera of the game is paused meanwhile, and is never moved.
    ///
    /// Hold the right mouse button to look around, and then use WASD to move, Q and E to move down and up, Shift to move faster,
    /// and the scroll wheel to change the speed.
    /// </summary>
    class EditorCamera final
    {
    public:

        void setup(ServiceProvider& services, ObjectPool& objectPool) noexcept;

        /// <summary>
        /// Call once per frame, before any systems run.
        /// </summary>
        /// <param name="input">All input, as the camera is not part of the game.</param>
        /// <param name="isMouseFree">Is the mouse over the scene?</param>
        void update(InputState const& input, bool isMouseFree, float dt) noexcept;

        /// <summary>
        /// Is the user looking around right now? The cursor is locked, and the keyboard belongs to the camera.
        /// </summary>
        [[nodiscard]] bool isFlying() const noexcept { return m_isFlying; }

    private:

        void activate(InputState const& input) noexcept;
        void deactivate() noexcept;
        void create(Camera const* gameCamera) noexcept;
        void copySettings(Camera& camera) const noexcept;
        void fly(Camera& camera, InputState const& input, bool isMouseFree, float dt) noexcept;
        void applyPose(Camera& camera) const noexcept;
        [[nodiscard]] vec3 getForward() const noexcept;

        Input* m_pInput{ nullptr };
        World* m_pWorld{ nullptr };
        SceneView* m_pSceneView{ nullptr };
        ObjectPool* m_pObjectPool{ nullptr };
        CameraManager* m_pCameraManager{ nullptr };

        CameraHandle m_camera{};
        CameraHandle m_gameCamera{};
        CameraHandle m_pausedCamera{};          // The main camera at the time that editing started. The game can have another one by now.
        CursorMode m_gameCursorMode{ CursorMode::Normal };
        bool m_wasGameCameraActive{ false };
        bool m_isActive{ false };

        vec3 m_position{ 0.0f, 2.0f, -10.0f };
        float m_yaw{ 0.0f };                    // Radians
        float m_pitch{ 0.0f };                  // Radians, positive is up
        float m_speed{ 5.0f };                  // Meters per second
        vec2 m_lastMousePosition{};
        bool m_isFlying{ false };
    };
}

#endif
