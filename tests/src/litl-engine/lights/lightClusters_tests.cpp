#include "tests.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <iterator>
#include <random>
#include <string>

#include "litl-core/constants.hpp"
#include "litl-core/math/types.hpp"
#include "litl-engine/lights/lightClusters.hpp"
#include "litl-engine/render/taa.hpp"

namespace litl::tests
{
    namespace
    {
        // ---------------------------------------------------------------------------------
        // C++ mirrors of clusters.slang and lightClusters.slang. Keep them in sync.
        // ---------------------------------------------------------------------------------

        constexpr float ClusterNear = 0.5f;
        constexpr float ClusterFar = 100.0f;
        constexpr float ClusterMiddleSlices = static_cast<float>(LightClusters::GridDepth - 2u);

        [[nodiscard]] uint32_t getClusterSlice(float viewDepth) noexcept
        {
            if (viewDepth < ClusterNear)
            {
                return 0u;
            }

            const float slice = std::log2(viewDepth / ClusterNear) * (ClusterMiddleSlices / std::log2(ClusterFar / ClusterNear));
            return std::min(1u + static_cast<uint32_t>(slice), LightClusters::GridDepth - 1u);
        }

        [[nodiscard]] float getClusterSliceStart(uint32_t slice) noexcept
        {
            return (slice == 0u) ? 0.0f : ClusterNear * std::pow(ClusterFar / ClusterNear, static_cast<float>(slice - 1u) / ClusterMiddleSlices);
        }

        [[nodiscard]] vec3 positionFromViewDepth(float u, float v, float viewDepth, mat4 const& projection) noexcept
        {
            const float clipW = (projection[2][3] * viewDepth) + projection[3][3];

            return vec3{
                ((((u * 2.0f) - 1.0f) * clipW) - (projection[2][0] * viewDepth) - projection[3][0]) / projection[0][0],
                ((((v * 2.0f) - 1.0f) * clipW) - (projection[2][1] * viewDepth) - projection[3][1]) / projection[1][1],
                viewDepth
            };
        }

        [[nodiscard]] bool reachesCluster(vec3 center, float range, uint32_t x, uint32_t y, uint32_t z, mat4 const& projection) noexcept
        {
            constexpr float lastSliceEnd = 1000000.0f;
            const float start = getClusterSliceStart(z);
            const float end = (z == (LightClusters::GridDepth - 1u)) ? lastSliceEnd : getClusterSliceStart(z + 1u);

            std::array<float, 3u> minimum{ lastSliceEnd, lastSliceEnd, lastSliceEnd };
            std::array<float, 3u> maximum{ -lastSliceEnd, -lastSliceEnd, -lastSliceEnd };

            for (uint32_t i = 0u; i < 8u; ++i)
            {
                const float u = static_cast<float>(x + (i & 1u)) / static_cast<float>(LightClusters::GridWidth);
                const float v = static_cast<float>(y + ((i >> 1u) & 1u)) / static_cast<float>(LightClusters::GridHeight);
                const vec3 corner = positionFromViewDepth(u, v, ((i >> 2u) == 0u) ? start : end, projection);
                const std::array<float, 3u> values{ corner.x(), corner.y(), corner.z() };

                for (uint32_t axis = 0u; axis < 3u; ++axis)
                {
                    minimum[axis] = std::min(minimum[axis], values[axis]);
                    maximum[axis] = std::max(maximum[axis], values[axis]);
                }
            }

            const std::array<float, 3u> position{ center.x(), center.y(), center.z() };
            float distanceSquared = 0.0f;

            for (uint32_t axis = 0u; axis < 3u; ++axis)
            {
                const float offset = position[axis] - std::clamp(position[axis], minimum[axis], maximum[axis]);
                distanceSquared += offset * offset;
            }

            return distanceSquared <= (range * range);
        }
    }

    LITL_TEST_CASE("Light cluster slices cover every depth", "[engine::lights::lightClusters]")
    {
        REQUIRE(getClusterSlice(0.0f) == 0u);
        REQUIRE(getClusterSlice(0.49f) == 0u);
        REQUIRE(getClusterSlice(0.5f) == 1u);
        REQUIRE(getClusterSlice(99.0f) == LightClusters::GridDepth - 2u);
        REQUIRE(getClusterSlice(101.0f) == LightClusters::GridDepth - 1u);
        REQUIRE(getClusterSlice(100000.0f) == LightClusters::GridDepth - 1u);

        for (uint32_t slice = 1u; slice < LightClusters::GridDepth; ++slice)
        {
            // Both functions have to agree on where a slice starts
            REQUIRE(getClusterSliceStart(slice) > getClusterSliceStart(slice - 1u));
            REQUIRE(getClusterSlice(getClusterSliceStart(slice) * 1.001f) == slice);
            REQUIRE(getClusterSlice(getClusterSliceStart(slice) * 0.999f) == slice - 1u);
        }
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Light clusters never miss a light", "[engine::lights::lightClusters]")
    {
        const mat4 perspective = mat4::perspective(constants::pi / 3.0f, 16.0f / 9.0f, 0.01f, 1000.0f);
        const std::array projections{ perspective, jitterProjection(perspective, vec2{ 0.4f, -0.3f }, vec2{ 64.0f, 36.0f }) };

        std::mt19937 random{ 1234u };
        std::uniform_real_distribution<float> unit{ 0.0f, 1.0f };
        uint32_t reached = 0u;
        uint32_t tested = 0u;

        for (uint32_t i = 0u; i < 20000u; ++i)
        {
            // A surface somewhere on screen, and a light that is just close enough to reach it
            const mat4& projection = projections[i % projections.size()];
            const float u = unit(random);
            const float v = unit(random);
            const float depth = 0.02f * std::pow(10000.0f, unit(random));
            const float range = 0.1f + (unit(random) * 10.0f);
            const vec3 surface = positionFromViewDepth(u, v, depth, projection);

            const float angle = unit(random) * 2.0f * constants::pi;
            const float height = (unit(random) * 2.0f) - 1.0f;
            const float radius = std::sqrt(1.0f - (height * height));
            const float distance = range * 0.99f;
            const vec3 light{ surface.x() + (radius * std::cos(angle) * distance), surface.y() + (radius * std::sin(angle) * distance), surface.z() + (height * distance) };

            const uint32_t x = std::min(static_cast<uint32_t>(u * static_cast<float>(LightClusters::GridWidth)), LightClusters::GridWidth - 1u);
            const uint32_t y = std::min(static_cast<uint32_t>(v * static_cast<float>(LightClusters::GridHeight)), LightClusters::GridHeight - 1u);

            REQUIRE(reachesCluster(light, range, x, y, getClusterSlice(depth), projection));

            // The clusters also have to rule lights out, or there is no point to them
            reached += reachesCluster(light, range, (x + 8u) % LightClusters::GridWidth, y, getClusterSlice(depth), projection) ? 1u : 0u;
            tested += 1u;
        }

        REQUIRE(reached < (tested * 3u / 4u));
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("clusters.slang matches LightClusters", "[engine::lights::lightClusters]")
    {
        std::ifstream file{ "assets/litl/shaders/litl/clusters.slang", std::ios::binary };
        REQUIRE(file.is_open());

        const std::string source{ std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>() };

        const std::array expected{
            "CLUSTER_GRID_WIDTH = " + std::to_string(LightClusters::GridWidth) + ";",
            "CLUSTER_GRID_HEIGHT = " + std::to_string(LightClusters::GridHeight) + ";",
            "CLUSTER_GRID_DEPTH = " + std::to_string(LightClusters::GridDepth) + ";",
            "MAX_CLUSTERED_LIGHTS = " + std::to_string(LightClusters::MaxLights) + ";"
        };

        for (const auto& text : expected)
        {
            INFO(text);
            REQUIRE(source.find(text) != std::string::npos);
        }
    } LITL_END_TEST_CASE
}
