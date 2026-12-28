#include <algorithm>
#include <array>
#include <cmath>

#include "litl-core/assert.hpp"
#include "litl-core/math/common.hpp"
#include "litl-engine/lights/shadows/pointShadows.hpp"

namespace litl
{
    namespace
    {
        struct FaceAxes
        {
            vec3 forward{};
            vec3 up{};
        };

        [[nodiscard]] FaceAxes getFaceAxes(uint32_t faceIndex) noexcept
        {
            const std::array<FaceAxes, PointShadowFaceCount> axes{
                FaceAxes{ .forward = vec3(1.0f, 0.0f, 0.0f), .up = vec3(0.0f, 1.0f, 0.0f) },
                FaceAxes{ .forward = vec3(-1.0f, 0.0f, 0.0f), .up = vec3(0.0f, 1.0f, 0.0f) },
                FaceAxes{ .forward = vec3(0.0f, 1.0f, 0.0f), .up = vec3(0.0f, 0.0f, 1.0f) },
                FaceAxes{ .forward = vec3(0.0f, -1.0f, 0.0f), .up = vec3(0.0f, 0.0f, 1.0f) },
                FaceAxes{ .forward = vec3(0.0f, 0.0f, 1.0f), .up = vec3(0.0f, 1.0f, 0.0f) },
                FaceAxes{ .forward = vec3(0.0f, 0.0f, -1.0f), .up = vec3(0.0f, 1.0f, 0.0f) }
            };

            return axes[faceIndex];
        }
    }

    float getPointShadowTanHalfFov(uint32_t resolution) noexcept
    {
        LITL_ASSERT_MSG((resolution > (2u * PointShadowBorderTexels)), "Point shadow resolution leaves no room inside of its border.", 1.0f);

        return static_cast<float>(resolution) / static_cast<float>(resolution - (2u * PointShadowBorderTexels));
    }

    float getPointShadowNear(float range) noexcept
    {
        return std::min(PointShadowNearPlane, range * 0.5f);
    }

    PointShadowFace createPointShadowFace(vec3 positionWS, float range, uint32_t resolution, uint32_t faceIndex) noexcept
    {
        LITL_ASSERT_MSG((faceIndex < PointShadowFaceCount), "Point shadow face index is out of range.", {});

        const auto axes = getFaceAxes(faceIndex);
        const float fov = 2.0f * std::atan(getPointShadowTanHalfFov(resolution));

        PointShadowFace face{};
        face.view = mat4::lookAt(positionWS, positionWS + axes.forward, axes.up);
        face.proj = mat4::perspective(fov, 1.0f, getPointShadowNear(range), range);
        face.viewProj = face.proj * face.view;

        return face;
    }

    float calculatePointShadowImportance(PointShadowCandidate const& candidate, std::span<vec3 const> cameraPositions) noexcept
    {
        constexpr float MinDistanceSquared = 1.0f;          // Lights within one unit of a camera are all equally close
        float importance = 0.0f;

        for (const auto& cameraPosition : cameraPositions)
        {
            const float distanceSquared = (candidate.positionWS - cameraPosition).lengthSquared();
            importance = std::max(importance, candidate.intensity / std::max(distanceSquared, MinDistanceSquared));
        }

        return importance;
    }

    void selectPointShadowLights(std::vector<PointShadowCandidate>& candidates, std::span<vec3 const> cameraPositions, std::span<Entity const> previous, uint32_t maxCount) noexcept
    {
        const auto score = [cameraPositions, previous](PointShadowCandidate const& candidate) -> float
            {
                const bool hadShadow = std::ranges::find(previous, candidate.entity) != previous.end();
                return calculatePointShadowImportance(candidate, cameraPositions) * (hadShadow ? PointShadowKeepFactor : 1.0f);
            };

        // Also drops NaN, which would break the sort.
        std::erase_if(candidates, [&score](PointShadowCandidate const& candidate) { return !(score(candidate) > 0.0f); });

        // The lights are gathered by parallel jobs, so their order changes between frames. The entity breaks ties the same way every time.
        std::ranges::sort(candidates, [&score](PointShadowCandidate const& a, PointShadowCandidate const& b)
            {
                const float scoreA = score(a);
                const float scoreB = score(b);

                return (scoreA != scoreB) ? (scoreA > scoreB) : (a.entity < b.entity);
            });

        if (candidates.size() > maxCount)
        {
            candidates.resize(maxCount);
        }
    }
}
