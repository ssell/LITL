#ifndef LITL_ENGINE_CAMERAS_CAMERA_MANAGER_H__
#define LITL_ENGINE_CAMERAS_CAMERA_MANAGER_H__

#include <memory>
#include <span>

#include "litl-core/api.hpp"
#include "litl-core/authority.hpp"
#include "litl-ecs/entity/entity.hpp"
#include "litl-engine/objects/objectHandles.hpp"

namespace litl
{
    class CameraSettingsSystem;
    class Engine;
    class EngineCallbacks;
    class ServiceProvider;

    /// <summary>
    /// A camera that wants to be the main camera.
    /// </summary>
    struct MainCameraCandidate
    {
        Entity entity{};
        CameraHandle camera{};
        uint32_t priority{ 0u };
    };

    /// <summary>
    /// Returns the camera with the highest priority, and out of those the one with the lowest entity index. Invalid if there are none.
    /// </summary>
    [[nodiscard]] LITL_API CameraHandle chooseMainCamera(std::span<MainCameraCandidate const> candidates) noexcept;

    /// <summary>
    /// Keeps one Camera for each entity that has CameraSettings and a Transform.
    /// </summary>
    class CameraManager
    {
    public:

        LITL_API CameraManager();
        LITL_API ~CameraManager();

        CameraManager(CameraManager const&) = delete;
        CameraManager& operator=(CameraManager const&) = delete;

        void setup(Authority<Engine> auth, ServiceProvider& services) noexcept;

        /// <summary>
        /// Marks the entity as a camera for this frame. Entities that are not marked lose their Camera. Can be called from any thread.
        /// </summary>
        void markActive(Authority<CameraSettingsSystem> auth, Entity entity) noexcept;

        /// <summary>
        /// Creates, updates and destroys the cameras. Must run before the scene updates its cameras.
        /// </summary>
        void onPreRender(Authority<EngineCallbacks> auth) noexcept;

        /// <summary>
        /// Returns the Camera of an entity with CameraSettings, or an invalid handle. It exists from the first frame that the entity is part of.
        /// </summary>
        [[nodiscard]] LITL_API CameraHandle getCamera(Entity entity) const noexcept;

        /// <summary>
        /// The camera that is chosen by CameraSettings::isMainCamera, or an invalid handle if there is none.
        /// Not affected by setOverrideCamera.
        /// </summary>
        [[nodiscard]] LITL_API CameraHandle getMainCamera() const noexcept;

        /// <summary>
        /// For looking at the scene with a camera of your own, such as that of an editor. As long as it is set none of the cameras with
        /// CameraSettings draw, and SceneView::getMainCamera is left alone. Pass an invalid handle to stop.
        /// </summary>
        LITL_API void setOverrideCamera(CameraHandle camera) noexcept;

    private:

        struct Impl;
        std::unique_ptr<Impl> m_pImpl;
    };
}

#endif
