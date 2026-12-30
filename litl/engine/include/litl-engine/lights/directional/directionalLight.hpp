#ifndef LITL_ENGINE_LIGHTS_DIRECTIONAL_H__
#define LITL_ENGINE_LIGHTS_DIRECTIONAL_H__

#include "litl-ecs/describeComponent.hpp"
#include "litl-ecs/entity/entity.hpp"
#include "litl-core/math/types.hpp"
#include "litl-engine/lights/shadows/shadowBiasSettings.hpp"

namespace litl
{
    /// <summary>
    /// Directional light component attached to an entity.
    /// </summary>
    struct DirectionalLight
    {
        static constexpr float DaylightLux = 100000.0f;

        color color{ colors::White };       // Color of the light.
        float intensity{ DaylightLux };     // Illuminance in lux, on a surface that faces the light. Roughly 100,000 for full sun, 1,000 for an overcast day, and 0.25 for a full moon.
        ShadowBiasSettings shadowBias{};    // Optional shadow depth bias override. Ignored unless overidesDepthBias is true.
        bool castsShadows{ false };         // Does this light source cast shadows?
        bool overridesDepthBias{ false };   // Does this light specify its own ShadowDepthBias override?
    };

    /// <summary>
    /// Directional light data as it is stored on the GPU.
    /// </summary>
    struct DirectionalLightData
    {
        vec4 colorIntensity{};              // Color RGB + Intensity (color.r, color.g, color.b, intensity)
        vec3 toLight{ vec3::forward() };    // Opposite direction that the light is travelling along.
        uint32_t shadowIndex{ 0u };         // Shadow map index that correlates to this light.
    };

    /// <summary>
    /// Pairing of directional light data and the entity it is associated with.
    /// </summary>
    struct DirectionalLightDataEntity
    {
        DirectionalLightData data{};
        Entity entity{};
        ShadowBiasSettings shadowBias{};
        bool castsShadows{ false };
        bool biasOverride{ false };
    };

    static_assert(sizeof(DirectionalLightData) % 16u == 0u);

    /// <summary>
    /// Creates the data of a light from its component and the world matrix of the entity it is attached to. It shines along the forward of that matrix.
    /// </summary>
    [[nodiscard]] DirectionalLightDataEntity createDirectionalLightData(Entity entity, DirectionalLight const& light, mat4 const& worldMatrix) noexcept;
}

LITL_DESCRIBE_COMPONENT(litl::DirectionalLight,
    LITL_FIELD(color),
    LITL_FIELD(intensity, { .min = 0.0f, .unit = "lux" }),
    LITL_FIELD(castsShadows),
    LITL_FIELD(overridesDepthBias),
    LITL_FIELD(shadowBias));

#endif