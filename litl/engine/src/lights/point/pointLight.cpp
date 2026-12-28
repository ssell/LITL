#include <cmath>

#include "litl-engine/constants.hpp"
#include "litl-engine/lights/point/pointLight.hpp"

namespace litl
{
    bool isPointLightVisible(PointLight const& light) noexcept
    {
        return std::isfinite(light.intensity) && std::isfinite(light.range) && (light.intensity > 0.0f) && (light.range > 0.0f);
    }

    PointLightData createPointLightData(PointLight const& light, mat4 const& worldMatrix) noexcept
    {
        const float* position = worldMatrix[3];

        return PointLightData{
            .positionWS = vec3(position[0], position[1], position[2]),
            .range = light.range,
            .colorIntensity = vec3(light.color.r() * light.intensity, light.color.g() * light.intensity, light.color.b() * light.intensity),
            .shadowIndex = constants::uint32_null_index
        };
    }
}
