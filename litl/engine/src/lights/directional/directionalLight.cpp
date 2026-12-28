#include "litl-engine/constants.hpp"
#include "litl-engine/lights/directional/directionalLight.hpp"

namespace litl
{
    DirectionalLightDataEntity createDirectionalLightData(Entity entity, DirectionalLight const& light, mat4 const& worldMatrix) noexcept
    {
        return DirectionalLightDataEntity{
            .data = DirectionalLightData{
                .colorIntensity = vec4(light.color.r(), light.color.g(), light.color.b(), light.intensity),
                .toLight = -worldMatrix.forward(),
                .shadowIndex = constants::uint32_null_index
            },
            .entity = entity,
            .shadowBias = light.shadowBias,
            .castsShadows = light.castsShadows,
            .biasOverride = light.overridesDepthBias
        };
    }
}
