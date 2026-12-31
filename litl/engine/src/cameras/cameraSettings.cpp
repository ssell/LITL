#include <cmath>
#include <string_view>

#include "litl-core/logging/logging.hpp"
#include "litl-core/math/common.hpp"
#include "litl-engine/cameras/cameraSettings.hpp"

namespace litl
{
    namespace
    {
        constexpr float MaxDistance = 1.0e9f;
        constexpr float MinOrthographicSize = 0.001f;

        void sanitizeValue(float& value, std::string_view name, float min, float max, float fallback) noexcept
        {
            const float original = value;
            value = std::isnan(value) ? fallback : clamp(value, min, max);

            if (value != original)          // Also true for NaN
            {
                logWarning("Camera setting '", name, "' can not be ", original, ". Using ", value, ".");
            }
        }

        /// <summary>
        /// The projection divides by the distance between the two. They may be swapped, which mirrors the image.
        /// </summary>
        void sanitizeSides(float& low, float& high, std::string_view name, float fallbackLow, float fallbackHigh) noexcept
        {
            sanitizeValue(low, name, -MaxDistance, MaxDistance, fallbackLow);
            sanitizeValue(high, name, -MaxDistance, MaxDistance, fallbackHigh);

            if (std::abs(high - low) < MinOrthographicSize)
            {
                logWarning("Camera setting '", name, "' has no size. Using the default.");
                low = fallbackLow;
                high = fallbackHigh;
            }
        }
    }

    void CameraSettings::sanitize() noexcept
    {
        const CameraSettings defaults{};

        if ((projection != CameraProjection::Perspective) && (projection != CameraProjection::Orthographic))
        {
            logWarning("Camera setting 'projection' is not a known projection. Using perspective.");
            projection = CameraProjection::Perspective;
        }

        sanitizeValue(fieldOfView, "fieldOfView", MinFieldOfView, MaxFieldOfView, defaults.fieldOfView);
        sanitizeSides(orthographic.left, orthographic.right, "orthographic.left/right", defaults.orthographic.left, defaults.orthographic.right);
        sanitizeSides(orthographic.bottom, orthographic.top, "orthographic.bottom/top", defaults.orthographic.bottom, defaults.orthographic.top);

        sanitizeValue(nearPlane, "nearPlane", MinNearPlane, MaxDistance, defaults.nearPlane);
        sanitizeValue(farPlane, "farPlane", nearPlane * 1.01f, MaxDistance * 2.0f, (std::max)(defaults.farPlane, nearPlane * 2.0f));

        // The viewport has to stay on the screen. The offset leaves room for more than the smallest size, so that rounding can not make it too small.
        constexpr float maxOffset = 1.0f - (2.0f * MinViewportSize);
        vec2 offset = viewport.offset;
        vec2 extents = viewport.extents;
        sanitizeValue(offset.x(), "viewport.offset.x", 0.0f, maxOffset, 0.0f);
        sanitizeValue(offset.y(), "viewport.offset.y", 0.0f, maxOffset, 0.0f);
        sanitizeValue(extents.x(), "viewport.extents.x", MinViewportSize, 1.0f - offset.x(), 1.0f - offset.x());
        sanitizeValue(extents.y(), "viewport.extents.y", MinViewportSize, 1.0f - offset.y(), 1.0f - offset.y());
        viewport = ViewportDescriptor{ .offset = offset, .extents = extents };

        if (!std::isfinite(clearColor.r()) || !std::isfinite(clearColor.g()) || !std::isfinite(clearColor.b()) || !std::isfinite(clearColor.a()))
        {
            logWarning("Camera setting 'clearColor' is not finite. Using the default.");
            clearColor = defaults.clearColor;
        }

        if (!between(shadows.cascadeCount, 1u, constants::MaxShadowCascades))
        {
            logWarning("Camera setting 'shadows.cascadeCount' can not be ", shadows.cascadeCount, ". Clamping.");
            shadows.cascadeCount = clamp(shadows.cascadeCount, 1u, constants::MaxShadowCascades);
        }

        postProcess.sanitize();
    }

    void applyCameraSettings(CameraSettings const& settings, Camera& camera) noexcept
    {
        camera.setActive(settings.enabled);
        camera.setProjection(settings.projection);
        camera.setFieldOfView(degreesToRadians(settings.fieldOfView));
        camera.setOrthographicBounds(settings.orthographic.left, settings.orthographic.right, settings.orthographic.bottom, settings.orthographic.top);
        camera.setClipPlanes(settings.nearPlane, settings.farPlane);
        camera.setViewport(settings.viewport);
        camera.setClearColor(settings.clearColor);
        camera.setCameraPriority(settings.priority);
        camera.setShadowsEnabled(settings.shadows.enabled);
        camera.setShadowCascadeCount(settings.shadows.cascadeCount);
        camera.setPostProcessSettings(settings.overridesPostProcess ? std::optional{ settings.postProcess } : std::nullopt);

        const auto setFeature = [&camera](CameraFeatureFlagBits feature, bool enabled)
            {
                enabled ? camera.enableFeature(feature) : camera.disableFeature(feature);
            };

        setFeature(CameraFeatureFlagBits::Deferred, settings.deferred);
        setFeature(CameraFeatureFlagBits::Ssao, settings.ssao);
        setFeature(CameraFeatureFlagBits::Bloom, settings.bloom);
        setFeature(CameraFeatureFlagBits::Taa, settings.taa);
    }
}
