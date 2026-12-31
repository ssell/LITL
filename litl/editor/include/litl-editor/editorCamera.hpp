#ifndef LITL_EDITOR_EDITOR_CAMERA_H__
#define LITL_EDITOR_EDITOR_CAMERA_H__

#include "litl-core/math/types.hpp"
#include "litl-engine/objects/objectHandles.hpp"
#include "litl-platform/input/input.hpp"

namespace litl
{
    class Camera;
    class ObjectPool;
    class RenderManager;
    class SceneView;
    class ServiceProvider;
    class World;
}

namespace litl::editor
{
    /// <summary>
    /// The camera of the Scene panel. It is not part of the game, and works the same whether that is running or not.
    /// It has none of the effects of the game's main camera, but follows its exposure. The scene could otherwise be black or white.
    ///
    /// Hold the right mouse button to look around, and then use WASD to move, Q and E to move down and up, Shift to move faster,
    /// and the scroll wheel to change the speed.
    /// </summary>
    class EditorCamera final
    {
    public:

        void setup(ServiceProvider& services, RenderManager& renderManager, ObjectPool& objectPool) noexcept;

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

        /// <summary>
        /// Unlocks the cursor. Has no effect if the camera is not flying.
        /// </summary>
        void stopFlying() noexcept;

    private:

        void create(Camera const* gameCamera) noexcept;
        void copyExposure(Camera& camera, Camera const* gameCamera) const noexcept;
        void fly(Camera& camera, InputState const& input, bool isMouseFree, float dt) noexcept;
        void applyPose(Camera& camera) const noexcept;
        [[nodiscard]] vec3 getForward() const noexcept;

        Input* m_pInput{ nullptr };
        World* m_pWorld{ nullptr };
        SceneView* m_pSceneView{ nullptr };
        RenderManager* m_pRenderManager{ nullptr };
        ObjectPool* m_pObjectPool{ nullptr };

        CameraHandle m_camera{};
        bool m_isCreated{ false };              // Or at least tried to

        vec3 m_position{ 0.0f, 2.0f, -10.0f };
        float m_yaw{ 0.0f };                    // Radians
        float m_pitch{ 0.0f };                  // Radians, positive is up
        float m_speed{ 5.0f };                  // Meters per second
        vec2 m_lastMousePosition{};
        bool m_isFlying{ false };
    };
}

#endif
