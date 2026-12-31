#ifndef LITL_ENGINE_CAMERAS_CAMERA_SETTINGS_H__
#define LITL_ENGINE_CAMERAS_CAMERA_SETTINGS_H__

#include "litl-core/api.hpp"
#include "litl-core/math/types.hpp"
#include "litl-ecs/describeComponent.hpp"
#include "litl-engine/constants.hpp"
#include "litl-engine/objects/camera.hpp"
#include "litl-engine/render/postProcessSettings.hpp"

namespace litl
{
    /// <summary>
    /// Makes an entity with a Transform into a camera. The engine creates the Camera for it, and destroys that again together with the component.
    ///
    ///     commands.addComponent<Transform>(entity, Transform::create(position, rotation));
    ///     commands.addComponent<CameraSettings>(entity, CameraSettings{ .isMainCamera = true });
    ///
    /// The component is what counts: it is copied to the Camera every frame, so anything set on that Camera directly is lost again.
    /// Values that are out of range are corrected in the copy, not in the component.
    ///
    /// Cameras from ObjectPool::createCamera do not have this component, and are not affected by any of this.
    /// </summary>
    struct CameraSettings
    {
        static constexpr float MinFieldOfView = 1.0f;
        static constexpr float MaxFieldOfView = 179.0f;
        static constexpr float MinNearPlane = 0.001f;
        static constexpr float MinViewportSize = 0.01f;

        /// <summary>
        /// Does the camera draw at all?
        /// </summary>
        bool enabled{ true };

        /// <summary>
        /// Should this be SceneView::getMainCamera? Must be enabled for that. If there are several then the one with the highest priority is used.
        /// </summary>
        bool isMainCamera{ false };

        CameraProjection projection{ CameraProjection::Perspective };

        /// <summary>
        /// Vertical field of view, in degrees. Only for a perspective projection.
        /// </summary>
        float fieldOfView{ 60.0f };

        /// <summary>
        /// Only for an orthographic projection.
        /// </summary>
        OrthographicDescriptor orthographic{};

        float nearPlane{ 0.01f };
        float farPlane{ 1000.0f };

        /// <summary>
        /// The part of the screen that the camera draws to.
        /// </summary>
        ViewportDescriptor viewport{};

        color clearColor{ colors::Black };

        /// <summary>
        /// Cameras with a higher priority are drawn over those with a lower one. See CameraPriority.
        /// </summary>
        uint32_t priority{ static_cast<uint32_t>(CameraPriority::Medium) };

        // See CameraFeatureFlagBits. SSAO and TAA only have an effect together with deferred.
        bool deferred{ false };
        bool ssao{ false };
        bool bloom{ false };
        bool taa{ false };

        CameraShadowSettings shadows{};

        /// <summary>
        /// If not set then EngineConfiguration::postProcess is used instead of the postProcess below.
        /// </summary>
        bool overridesPostProcess{ false };
        PostProcessSettings postProcess{};

        /// <summary>
        /// Corrects values that a camera can not be used with.
        /// </summary>
        LITL_API void sanitize() noexcept;
    };

    /// <summary>
    /// Copies the settings to the camera, except for isMainCamera as that depends on the other cameras. They must be sanitized already.
    /// </summary>
    LITL_API void applyCameraSettings(CameraSettings const& settings, Camera& camera) noexcept;
}

LITL_DESCRIBE_COMPONENT(litl::CameraSettings,
    LITL_FIELD(enabled),
    LITL_FIELD(isMainCamera),
    LITL_FIELD(projection),
    LITL_FIELD(fieldOfView, { .min = Self::MinFieldOfView, .max = Self::MaxFieldOfView, .unit = "deg" }),
    LITL_FIELD(orthographic),
    LITL_FIELD(nearPlane, { .min = Self::MinNearPlane, .unit = "m" }),
    LITL_FIELD(farPlane, { .min = Self::MinNearPlane, .unit = "m" }),
    LITL_FIELD(viewport),
    LITL_FIELD(clearColor),
    LITL_FIELD(priority),
    LITL_FIELD(deferred),
    LITL_FIELD(ssao),
    LITL_FIELD(bloom),
    LITL_FIELD(taa),
    LITL_FIELD(shadows),
    LITL_FIELD(overridesPostProcess),
    LITL_FIELD(postProcess));

#endif
