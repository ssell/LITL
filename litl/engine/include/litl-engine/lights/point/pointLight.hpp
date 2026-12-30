#ifndef LITL_ENGINE_LIGHTS_POINT_H__
#define LITL_ENGINE_LIGHTS_POINT_H__

#include "litl-ecs/describeComponent.hpp"
#include "litl-ecs/entity/entity.hpp"
#include "litl-core/math/types.hpp"

namespace litl
{
    /// <summary>
    /// Point light component attached to an entity. Shines equally in every direction from the position of the entity.
    /// </summary>
    struct PointLight
    {
        color color{ colors::White };       // Color of the light.
        float intensity{ 100.0f };          // Luminous intensity in candela. Roughly 1 for a candle and 65 for an 800 lumen bulb (lumen / 4 pi).
        float range{ 10.0f };               // Distance in world units (meters) at which the light has faded to nothing. Not affected by the scale of the entity.
        bool castsShadows{ false };         // Should this light cast shadows? Only the most important ones get one, see ShadowConfiguration::maxShadowedPointLights.
    };

    /// <summary>
    /// Point light data as it is stored on the GPU. Must match PointLight in lighting.slang.
    /// </summary>
    struct PointLightData
    {
        vec3 positionWS{};                  // World-space position.
        float range{ 0.0f };                // See PointLight::range.
        vec3 colorIntensity{};              // Color RGB * intensity.
        uint32_t shadowIndex{ 0u };         // First of the six layers of its shadow in the point shadow pool. Null index if it has none.
    };

    static_assert(sizeof(PointLightData) == 32u);

    /// <summary>
    /// Can the light have any effect? False if the intensity or range is not a positive and finite number.
    /// </summary>
    [[nodiscard]] bool isPointLightVisible(PointLight const& light) noexcept;

    /// <summary>
    /// Creates the data of a light from its component and the world matrix of the entity it is attached to.
    /// </summary>
    [[nodiscard]] PointLightData createPointLightData(PointLight const& light, mat4 const& worldMatrix) noexcept;
}

LITL_DESCRIBE_COMPONENT(litl::PointLight,
    LITL_FIELD(color),
    LITL_FIELD(intensity, { .min = 0.0f, .unit = "cd" }),
    LITL_FIELD(range, { .min = 0.0f, .unit = "m" }),
    LITL_FIELD(castsShadows));

#endif
