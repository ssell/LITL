#include <cmath>
#include <string_view>

#include "litl-core/logging/logging.hpp"
#include "litl-core/math/common.hpp"
#include "litl-engine/render/postProcessSettings.hpp"

namespace litl
{
    namespace
    {
        void sanitizeValue(float& value, std::string_view name, float min, float max, float fallback) noexcept
        {
            if (std::isnan(value))
            {
                // Clamping does not get rid of a NaN.
                logWarning("Post process setting '", name, "' is not a number. Using ", fallback, ".");
                value = fallback;
            }
            else if (!between(value, min, max))
            {
                logWarning("Post process setting '", name, "' is outside of acceptable range of [", min, ", ", max, "]. Clamping.");
                value = clamp(value, min, max);
            }
        }

        [[nodiscard]] bool isPositiveFinite(float value) noexcept
        {
            return std::isfinite(value) && (value > 0.0f);
        }
    }

    float exposureFromEV100(float ev100) noexcept
    {
        return 1.0f / (1.2f * std::exp2(ev100));
    }

    float ev100FromCamera(float aperture, float shutterSeconds, float iso) noexcept
    {
        if (!isPositiveFinite(aperture) || !isPositiveFinite(shutterSeconds) || !isPositiveFinite(iso))
        {
            return NeutralEV100;
        }

        return std::log2(((aperture * aperture) / shutterSeconds) * (100.0f / iso));
    }

    vec2 getVignetteScale(float roundness, float aspectRatio) noexcept
    {
        // Stretching x by the aspect ratio makes both axes cover the same number of pixels per unit, which turns the ellipse into a circle.
        const float x = std::lerp(1.0f, isPositiveFinite(aspectRatio) ? aspectRatio : 1.0f, roundness);
        const float cornerDistance = std::sqrt((x * x) + 1.0f);

        return vec2{ x / cornerDistance, 1.0f / cornerDistance };
    }

    void PostProcessSettings::sanitize() noexcept
    {
        constexpr PostProcessSettings defaults{};

        if (toneMapper >= ToneMapper::Count)
        {
            logWarning("Post process setting 'toneMapper' is not a known tone mapper. Disabling tone mapping.");
            toneMapper = ToneMapper::None;
        }

        if (debugView >= DebugView::Count)
        {
            logWarning("Post process setting 'debugView' is not a known debug view. Disabling it.");
            debugView = DebugView::None;
        }

        sanitizeValue(ev100, "ev100", MinEV100, MaxEV100, defaults.ev100);
        sanitizeValue(ssao.radius, "ssao.radius", SsaoSettings::MinRadius, SsaoSettings::MaxRadius, defaults.ssao.radius);
        sanitizeValue(ssao.intensity, "ssao.intensity", 0.0f, SsaoSettings::MaxIntensity, defaults.ssao.intensity);
        sanitizeValue(bloom.intensity, "bloom.intensity", 0.0f, 1.0f, defaults.bloom.intensity);
        sanitizeValue(bloom.radius, "bloom.radius", 0.0f, 1.0f, defaults.bloom.radius);
        sanitizeValue(vignette.intensity, "vignette.intensity", 0.0f, 1.0f, defaults.vignette.intensity);
        sanitizeValue(vignette.smoothness, "vignette.smoothness", 0.0f, 1.0f, defaults.vignette.smoothness);
        sanitizeValue(vignette.roundness, "vignette.roundness", 0.0f, 1.0f, defaults.vignette.roundness);
    }
}
