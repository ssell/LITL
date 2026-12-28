#include "tests.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include "litl-engine/constants.hpp"
#include "litl-engine/ecs/components/transform.hpp"
#include "litl-engine/lights/point/pointLight.hpp"

namespace litl::tests
{
    namespace
    {
        [[nodiscard]] bool isClose(float a, float b, float tolerance = 0.0001f) noexcept
        {
            return std::abs(a - b) <= tolerance;
        }

        // Copy of calcPointLightAttenuation in lighting.slang. Change both together.
        [[nodiscard]] float calcPointLightAttenuation(float distanceSquared, float range) noexcept
        {
            constexpr float MinLightDistanceSquared = 0.0001f;
            const float ratioSquared = distanceSquared / (range * range);
            const float window = std::clamp(1.0f - (ratioSquared * ratioSquared), 0.0f, 1.0f);

            return (window * window) / std::max(distanceSquared, MinLightDistanceSquared);
        }
    }

    LITL_TEST_CASE("Point light position comes from the world matrix", "[engine::lights::pointLight]")
    {
        const mat4 world = Transform::create(vec3{ 5.0f, 6.0f, 7.0f }, quat::fromEuler(30.0f, 90.0f, 0.0f), 3.0f).getWorldMatrix();
        const auto light = createPointLightData(PointLight{ .color = color{ 0.25f, 0.5f, 1.0f }, .intensity = 200.0f, .range = 8.0f }, world);

        REQUIRE(isClose(light.positionWS.x(), 5.0f));
        REQUIRE(isClose(light.positionWS.y(), 6.0f));
        REQUIRE(isClose(light.positionWS.z(), 7.0f));
        REQUIRE(light.range == 8.0f);                   // Not scaled
        REQUIRE(light.colorIntensity.x() == 50.0f);
        REQUIRE(light.colorIntensity.y() == 100.0f);
        REQUIRE(light.colorIntensity.z() == 200.0f);
        REQUIRE(light.shadowIndex == constants::uint32_null_index);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Point lights without an effect are not visible", "[engine::lights::pointLight]")
    {
        constexpr float infinity = std::numeric_limits<float>::infinity();
        constexpr float nan = std::numeric_limits<float>::quiet_NaN();

        REQUIRE(isPointLightVisible(PointLight{}));

        for (const float invalid : { 0.0f, -1.0f, infinity, nan })
        {
            REQUIRE(isPointLightVisible(PointLight{ .intensity = invalid }) == false);
            REQUIRE(isPointLightVisible(PointLight{ .range = invalid }) == false);
        }
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Point light attenuation", "[engine::lights::pointLight]")
    {
        // Close to the inverse-square law up to half the range
        REQUIRE(isClose(calcPointLightAttenuation(1.0f, 10.0f), 1.0f, 0.001f));
        REQUIRE(isClose(calcPointLightAttenuation(4.0f, 10.0f), 0.25f, 0.001f));
        REQUIRE(calcPointLightAttenuation(25.0f, 10.0f) > (0.85f / 25.0f));

        // Fades to exactly zero at the range, without a visible edge
        REQUIRE(calcPointLightAttenuation(100.0f, 10.0f) == 0.0f);
        REQUIRE(calcPointLightAttenuation(400.0f, 10.0f) == 0.0f);
        REQUIRE(calcPointLightAttenuation(9.9f * 9.9f, 10.0f) < 0.0001f);

        // Finite at the light itself
        REQUIRE(isClose(calcPointLightAttenuation(0.0f, 10.0f), 10000.0f, 0.01f));
    } LITL_END_TEST_CASE
}
