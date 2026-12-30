#ifndef LITL_ENGINE_RENDER_POST_PROCESS_SETTINGS_H__
#define LITL_ENGINE_RENDER_POST_PROCESS_SETTINGS_H__

#include "litl-core/api.hpp"
#include "litl-core/math/types.hpp"
#include "litl-core/reflection.hpp"
#include "litl-engine/render/debugView.hpp"
#include "litl-engine/render/tonemapping.hpp"

namespace litl
{
    /// <summary>
    /// The EV100 that results in an exposure of 1, so colors are left as they are. log2(1 / 1.2).
    /// </summary>
    inline constexpr float NeutralEV100 = -0.263034406f;

    /// <summary>
    /// Converts an EV100 to the linear multiplier that scene color is exposed with: 1 / (1.2 * 2^EV100).
    /// The scale is chosen so that the brightest luminance the camera is set up for, 1.2 * 2^EV100 nits, ends up at 1.
    /// Raising the EV100 by one halves the result: it describes how bright the scene is, so a higher value gives a darker image.
    /// </summary>
    [[nodiscard]] LITL_API float exposureFromEV100(float ev100) noexcept;

    /// <summary>
    /// Calculates the EV100 of a physical camera. Returns NeutralEV100 if any of the values is not positive and finite.
    /// </summary>
    /// <param name="aperture">The f-number, for example 16 for f/16.</param>
    /// <param name="shutterSeconds">For example 1/125.</param>
    /// <param name="iso">Sensor sensitivity, for example 100.</param>
    [[nodiscard]] LITL_API float ev100FromCamera(float aperture, float shutterSeconds, float iso) noexcept;

    /// <summary>
    /// The glow around bright areas. Only used by cameras with CameraFeatureFlagBits::Bloom, which is what turns it on.
    /// </summary>
    struct BloomSettings
    {
        /// <summary>
        /// How much of the image is replaced by its blurred version. 0 has no effect, 1 only shows the blurred version.
        /// </summary>
        float intensity{ 0.05f };

        /// <summary>
        /// How far the glow spreads, as the weight of each wider blur over the one before it. On the range [0, 1].
        /// </summary>
        float radius{ 0.7f };
    };

    /// <summary>
    /// Screen-space ambient occlusion: darkens the ambient light in corners and where surfaces touch. Direct light is not affected.
    /// Only used by cameras with CameraFeatureFlagBits::Ssao, which is what turns it on, and only on the Deferred shading path.
    /// </summary>
    struct SsaoSettings
    {
        static constexpr float MinRadius = 0.01f;
        static constexpr float MaxRadius = 10.0f;
        static constexpr float MaxIntensity = 4.0f;

        /// <summary>
        /// How far away a surface can be and still block ambient light, in world units. On the range [MinRadius, MaxRadius].
        /// </summary>
        float radius{ 0.5f };

        /// <summary>
        /// The power that the visibility is raised to. 0 has no effect, 1 is as calculated, and higher is darker. On the range [0, MaxIntensity].
        /// </summary>
        float intensity{ 1.0f };
    };

    struct VignetteSettings
    {
        /// <summary>
        /// How dark the corners get. 0 disables the vignette, 1 fades them to black.
        /// </summary>
        float intensity{ 0.0f };

        /// <summary>
        /// How far the fade reaches in from the corners. 0 only touches the very corners, 1 starts at the center.
        /// </summary>
        float smoothness{ 0.5f };

        /// <summary>
        /// 0 follows the shape of the camera viewport, 1 is a circle.
        /// </summary>
        float roundness{ 0.0f };
    };

    /// <summary>
    /// What the distance from the center of the viewport, on the range [-1, 1] per axis, has to be multiplied with to get the vignette shape.
    /// The length of the result is 0 in the center and always 1 in the corners, whatever the roundness or aspect ratio.
    /// </summary>
    /// <param name="roundness">See VignetteSettings::roundness.</param>
    /// <param name="aspectRatio">Width / height of the camera viewport on the screen, in pixels.</param>
    [[nodiscard]] LITL_API vec2 getVignetteScale(float roundness, float aspectRatio) noexcept;

    /// <summary>
    /// How the image of a camera is processed after it has been shaded.
    /// Has no enable flags for effects that need render targets (bloom, TAA, SSAO), those are camera features. See CameraFeatureFlagBits.
    /// </summary>
    struct PostProcessSettings
    {
        static constexpr float MinEV100 = -16.0f;
        static constexpr float MaxEV100 = 24.0f;

        ToneMapper toneMapper{ ToneMapper::None };

        /// <summary>
        /// The scene brightness to expose for. On the range [MinEV100, MaxEV100]. See exposureFromEV100.
        /// </summary>
        float ev100{ NeutralEV100 };

        /// <summary>
        /// Settings for the screen-space ambient occlusion. It is applied while shading and not afterwards, but is set per camera like the rest.
        /// </summary>
        SsaoSettings ssao{};

        /// <summary>
        /// Settings for the bloom post-process effect.
        /// </summary>
        BloomSettings bloom{};

        /// <summary>
        /// Settings for the vignette post-process effect.
        /// </summary>
        VignetteSettings vignette{};

        /// <summary>
        /// Only affects cameras on the Deferred shading path.
        /// </summary>
        DebugView debugView{ DebugView::None };

        /// <summary>
        /// Clamps values that are out of range, and resets those that are not a number or not a known enum value.
        /// </summary>
        LITL_API void sanitize() noexcept;
    };

    /// <summary>
    /// No tone mapping and neutral exposure, for scenes that are unlit or whose lights are not in physical units.
    /// A light of DirectionalLight::DaylightLux is far too bright for this.
    /// </summary>
    inline constexpr PostProcessSettings DefaultPostProcessNone{};

    /// <summary>
    /// Set up for daylight, so for a sun of DirectionalLight::DaylightLux. Lower the EV100 for anything darker.
    /// </summary>
    inline constexpr PostProcessSettings DefaultPostProcessACES{
        .toneMapper = ToneMapper::ACES,
        .ev100 = 14.44f,
        .vignette = VignetteSettings{
            .intensity = 0.6f
        }
    };

    /// <summary>
    /// Set up for daylight like DefaultPostProcessACES. Slightly darker, as this tone mapper keeps more of the brightness.
    /// </summary>
    inline constexpr PostProcessSettings DefaultPostProcessKhronos{ 
        .toneMapper = ToneMapper::KhronosNeutralPBR, 
        .ev100 = 14.76f,
        .vignette = VignetteSettings{
            .intensity = 0.6f
        }
    };
}

// The ranges below must match those in PostProcessSettings::sanitize. There is a test for this.

LITL_DESCRIBE(litl::BloomSettings,
    LITL_FIELD(intensity, { .min = 0.0f, .max = 1.0f }),
    LITL_FIELD(radius, { .min = 0.0f, .max = 1.0f }));

LITL_DESCRIBE(litl::SsaoSettings,
    LITL_FIELD(radius, { .min = Self::MinRadius, .max = Self::MaxRadius, .unit = "m" }),
    LITL_FIELD(intensity, { .min = 0.0f, .max = Self::MaxIntensity }));

LITL_DESCRIBE(litl::VignetteSettings,
    LITL_FIELD(intensity, { .min = 0.0f, .max = 1.0f }),
    LITL_FIELD(smoothness, { .min = 0.0f, .max = 1.0f }),
    LITL_FIELD(roundness, { .min = 0.0f, .max = 1.0f }));

LITL_DESCRIBE(litl::PostProcessSettings,
    LITL_FIELD(toneMapper),
    LITL_FIELD(ev100, { .min = Self::MinEV100, .max = Self::MaxEV100, .unit = "EV" }),
    LITL_FIELD(ssao),
    LITL_FIELD(bloom),
    LITL_FIELD(vignette),
    LITL_FIELD(debugView, { .notSaved = true }));

#endif
