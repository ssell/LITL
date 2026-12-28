#include "tests.hpp"

#include <algorithm>
#include <cmath>

#include "litl-engine/constants.hpp"
#include "litl-engine/ecs/components/transform.hpp"
#include "litl-engine/lights/directional/directionalLight.hpp"

namespace litl::tests
{
    namespace
    {
        [[nodiscard]] bool isNear(float a, float b, float tolerance = 0.0001f) noexcept
        {
            return std::abs(a - b) <= tolerance;
        }

        // Copy of calcCascadeBlend in lighting.slang. Change both together.
        [[nodiscard]] float calcCascadeBlend(float viewDepth, float cascadeStart, float cascadeEnd) noexcept
        {
            constexpr float CascadeBlendFraction = 0.1f;
            const float band = (cascadeEnd - cascadeStart) * CascadeBlendFraction;
            return (band > 0.0f) ? std::clamp((viewDepth - (cascadeEnd - band)) / band, 0.0f, 1.0f) : 0.0f;
        }
    }

    LITL_TEST_CASE("Light direction comes from the world matrix", "[engine::lights::directionalLight]")
    {
        // The scale must not end up in the direction
        const mat4 world = Transform::create(vec3{ 5.0f, 6.0f, 7.0f }, quat::fromEuler(0.0f, 90.0f, 0.0f), 3.0f).getWorldMatrix();
        const vec3 forward = world.forward();
        const auto light = createDirectionalLightData(Entity{ .index = 3u }, DirectionalLight{ .color = color{ 0.25f, 0.5f, 0.75f }, .intensity = 2.0f }, world);

        REQUIRE(isNear(std::abs(forward.x()), 1.0f));
        REQUIRE(isNear(light.data.toLight.x(), -forward.x()));
        REQUIRE(isNear(light.data.toLight.y(), -forward.y()));
        REQUIRE(isNear(light.data.toLight.z(), -forward.z()));
        REQUIRE(light.data.colorIntensity.x() == 0.25f);
        REQUIRE(light.data.colorIntensity.y() == 0.5f);
        REQUIRE(light.data.colorIntensity.z() == 0.75f);
        REQUIRE(light.data.colorIntensity.w() == 2.0f);
        REQUIRE(light.data.shadowIndex == constants::uint32_null_index);
        REQUIRE(light.entity.index == 3u);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Shadow settings are carried over", "[engine::lights::directionalLight]")
    {
        const DirectionalLight component{
            .shadowBias = ShadowBiasSettings{.depthBiasConstantFactor = -3.0f, .depthBiasSlopeFactor = -4.0f, .depthBiasClamp = 5.0f, .normalOffsetTexels = 6.0f },
            .castsShadows = true,
            .overridesDepthBias = true
        };

        const auto light = createDirectionalLightData(Entity{}, component, mat4::identity());
        const auto defaults = createDirectionalLightData(Entity{}, DirectionalLight{}, mat4::identity());

        REQUIRE(light.castsShadows == true);
        REQUIRE(light.biasOverride == true);
        REQUIRE(light.shadowBias.depthBiasConstantFactor == -3.0f);
        REQUIRE(light.shadowBias.depthBiasSlopeFactor == -4.0f);
        REQUIRE(light.shadowBias.depthBiasClamp == 5.0f);
        REQUIRE(light.shadowBias.normalOffsetTexels == 6.0f);
        REQUIRE(defaults.castsShadows == false);
        REQUIRE(defaults.biasOverride == false);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Cascade blend covers the whole band", "[engine::lights::directionalLight]")
    {
        // A band of 0.5 units, and one of 6 units
        for (const float cascadeEnd : { 5.0f, 60.0f })
        {
            const float band = cascadeEnd * 0.1f;

            REQUIRE(calcCascadeBlend(0.0f, 0.0f, cascadeEnd) == 0.0f);
            REQUIRE(isNear(calcCascadeBlend(cascadeEnd - band, 0.0f, cascadeEnd), 0.0f));
            REQUIRE(isNear(calcCascadeBlend(cascadeEnd - (band * 0.5f), 0.0f, cascadeEnd), 0.5f));
            REQUIRE(isNear(calcCascadeBlend(cascadeEnd, 0.0f, cascadeEnd), 1.0f));
        }

        REQUIRE(calcCascadeBlend(5.0f, 5.0f, 5.0f) == 0.0f);        // Empty cascade
    } LITL_END_TEST_CASE
}
