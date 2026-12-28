#include "tests.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <vector>

#include "litl-engine/constants.hpp"
#include "litl-engine/lights/shadows/pointShadows.hpp"
#include "litl-engine/lights/shadows/shadowConfiguration.hpp"

namespace litl::tests
{
    namespace
    {
        constexpr uint32_t TestResolution = 512u;
        constexpr float TestRange = 10.0f;

        [[nodiscard]] bool isClose(float a, float b, float tolerance = 0.0001f) noexcept
        {
            return std::abs(a - b) <= tolerance;
        }

        [[nodiscard]] vec3 project(mat4 const& viewProj, vec3 position) noexcept
        {
            const vec4 clip = viewProj * vec4(position.x(), position.y(), position.z(), 1.0f);
            return vec3(clip.x() / clip.w(), clip.y() / clip.w(), clip.z() / clip.w());
        }

        // The face of the major axis of a direction. Order: +X, -X, +Y, -Y, +Z, -Z.
        [[nodiscard]] uint32_t getMajorFace(vec3 direction) noexcept
        {
            const float x = std::abs(direction.x());
            const float y = std::abs(direction.y());
            const float z = std::abs(direction.z());

            if ((x >= y) && (x >= z))
            {
                return (direction.x() >= 0.0f) ? 0u : 1u;
            }

            if (y >= z)
            {
                return (direction.y() >= 0.0f) ? 2u : 3u;
            }

            return (direction.z() >= 0.0f) ? 4u : 5u;
        }

        [[nodiscard]] PointShadowCandidate candidate(uint32_t index, float distance, float intensity = 100.0f) noexcept
        {
            return PointShadowCandidate{ .entity = Entity{ .index = index, .version = 0u }, .lightIndex = index, .positionWS = vec3(distance, 0.0f, 0.0f), .range = TestRange, .intensity = intensity };
        }
    }

    LITL_TEST_CASE("Point shadow faces look along their axis", "[engine::lights::pointShadows]")
    {
        const vec3 position{ 3.0f, -4.0f, 5.0f };
        const std::array<vec3, PointShadowFaceCount> axes{
            vec3(1.0f, 0.0f, 0.0f), vec3(-1.0f, 0.0f, 0.0f), vec3(0.0f, 1.0f, 0.0f), vec3(0.0f, -1.0f, 0.0f), vec3(0.0f, 0.0f, 1.0f), vec3(0.0f, 0.0f, -1.0f)
        };

        for (uint32_t i = 0u; i < PointShadowFaceCount; ++i)
        {
            INFO("face " << i);
            const auto face = createPointShadowFace(position, TestRange, TestResolution, i);
            const vec3 nearPoint = project(face.viewProj, position + (axes[i] * PointShadowNearPlane));
            const vec3 farPoint = project(face.viewProj, position + (axes[i] * TestRange));

            REQUIRE(isClose(nearPoint.x(), 0.0f));
            REQUIRE(isClose(nearPoint.y(), 0.0f));
            REQUIRE(isClose(nearPoint.z(), 1.0f));          // Reverse-Z
            REQUIRE(isClose(farPoint.z(), 0.0f));
        }
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Point shadow faces cover every direction with a border to spare", "[engine::lights::pointShadows]")
    {
        const vec3 position{ 3.0f, -4.0f, 5.0f };
        std::array<PointShadowFace, PointShadowFaceCount> faces{};

        for (uint32_t i = 0u; i < PointShadowFaceCount; ++i)
        {
            faces[i] = createPointShadowFace(position, TestRange, TestResolution, i);
        }

        // The 90 degree part of a face ends this far from its center, in NDC.
        constexpr float Limit = 1.0f - (2.0f * static_cast<float>(PointShadowBorderTexels) / static_cast<float>(TestResolution));
        constexpr int32_t Steps = 8;
        float furthest = 0.0f;

        for (int32_t x = -Steps; x <= Steps; ++x)
        {
            for (int32_t y = -Steps; y <= Steps; ++y)
            {
                for (int32_t z = -Steps; z <= Steps; ++z)
                {
                    if ((x == 0) && (y == 0) && (z == 0))
                    {
                        continue;
                    }

                    const vec3 direction{ static_cast<float>(x), static_cast<float>(y), static_cast<float>(z) };
                    const vec3 ndc = project(faces[getMajorFace(direction)].viewProj, position + (direction * 0.5f));

                    INFO(x << ", " << y << ", " << z);
                    REQUIRE(std::abs(ndc.x()) <= (Limit + 0.0001f));
                    REQUIRE(std::abs(ndc.y()) <= (Limit + 0.0001f));
                    furthest = std::max(furthest, std::max(std::abs(ndc.x()), std::abs(ndc.y())));
                }
            }
        }

        REQUIRE(isClose(furthest, Limit));                  // The border is not larger than it has to be either.
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Point shadow near plane stays in front of tiny ranges", "[engine::lights::pointShadows]")
    {
        REQUIRE(getPointShadowNear(TestRange) == PointShadowNearPlane);
        REQUIRE(getPointShadowNear(0.02f) == 0.01f);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Point shadow selection prefers bright and close lights", "[engine::lights::pointShadows]")
    {
        const std::array<vec3, 1> cameras{ vec3{} };
        std::vector<PointShadowCandidate> lights{ candidate(0u, 20.0f), candidate(1u, 2.0f), candidate(2u, 4.0f), candidate(3u, 20.0f, 100000.0f) };

        selectPointShadowLights(lights, cameras, {}, 2u);

        REQUIRE(lights.size() == 2u);
        REQUIRE(lights[0].entity.index == 3u);              // Far, but much brighter
        REQUIRE(lights[1].entity.index == 1u);

        // The closest camera counts
        const std::array<vec3, 2> twoCameras{ vec3{}, vec3{ 20.0f, 0.0f, 0.0f } };
        lights = { candidate(0u, 20.0f), candidate(1u, 5.0f) };
        selectPointShadowLights(lights, twoCameras, {}, 1u);
        REQUIRE(lights[0].entity.index == 0u);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Point shadow selection is stable", "[engine::lights::pointShadows]")
    {
        const std::array<vec3, 1> cameras{ vec3{} };

        // Equal lights are chosen the same way, whatever order they are gathered in.
        std::vector<PointShadowCandidate> forward{ candidate(0u, 5.0f), candidate(1u, 5.0f), candidate(2u, 5.0f) };
        std::vector<PointShadowCandidate> backward{ candidate(2u, 5.0f), candidate(1u, 5.0f), candidate(0u, 5.0f) };
        selectPointShadowLights(forward, cameras, {}, 1u);
        selectPointShadowLights(backward, cameras, {}, 1u);
        REQUIRE(forward[0].entity == backward[0].entity);

        // A light keeps its shadow when another becomes slightly more important, but not when it is clearly so.
        const std::array<Entity, 1> previous{ Entity{ .index = 0u, .version = 0u } };
        std::vector<PointShadowCandidate> similar{ candidate(0u, 5.0f, 100.0f), candidate(1u, 5.0f, 110.0f) };
        selectPointShadowLights(similar, cameras, previous, 1u);
        REQUIRE(similar[0].entity.index == 0u);

        std::vector<PointShadowCandidate> different{ candidate(0u, 5.0f, 100.0f), candidate(1u, 5.0f, 150.0f) };
        selectPointShadowLights(different, cameras, previous, 1u);
        REQUIRE(different[0].entity.index == 1u);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Point shadow selection can be empty", "[engine::lights::pointShadows]")
    {
        const std::array<vec3, 1> cameras{ vec3{} };

        std::vector<PointShadowCandidate> noCameras{ candidate(0u, 5.0f) };
        selectPointShadowLights(noCameras, {}, {}, 4u);
        REQUIRE(noCameras.empty());

        std::vector<PointShadowCandidate> turnedOff{ candidate(0u, 5.0f) };
        selectPointShadowLights(turnedOff, cameras, {}, 0u);
        REQUIRE(turnedOff.empty());

        std::vector<PointShadowCandidate> invalid{ candidate(0u, 5.0f, std::numeric_limits<float>::quiet_NaN()), candidate(1u, 5.0f) };
        selectPointShadowLights(invalid, cameras, {}, 4u);
        REQUIRE(invalid.size() == 1u);
        REQUIRE(invalid[0].entity.index == 1u);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Point shadow settings are sanitized", "[engine::lights::pointShadows]")
    {
        ShadowConfiguration config{ .pointResolution = 1u, .maxShadowedPointLights = 100u };
        config.sanitize();
        REQUIRE(config.pointResolution == ShadowConfiguration::MinPointResolution);
        REQUIRE(config.maxShadowedPointLights == constants::MaxShadowedPointLights);

        ShadowConfiguration off{ .maxShadowedPointLights = 0u };
        off.sanitize();
        REQUIRE(off.maxShadowedPointLights == 0u);
        REQUIRE(off.pointResolution == 512u);
    } LITL_END_TEST_CASE
}
