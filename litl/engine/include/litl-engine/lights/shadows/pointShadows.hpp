#ifndef LITL_ENGINE_LIGHTS_POINT_SHADOWS_H__
#define LITL_ENGINE_LIGHTS_POINT_SHADOWS_H__

#include <cstdint>
#include <span>
#include <vector>

#include "litl-core/math/types.hpp"
#include "litl-ecs/entity/entity.hpp"

namespace litl
{
    /// <summary>
    /// A point light has one shadow map for each of these faces, in this order: +X, -X, +Y, -Y, +Z, -Z.
    /// </summary>
    constexpr uint32_t PointShadowFaceCount = 6u;

    /// <summary>
    /// Texels on each side of a face that lie beyond its 90 degrees. They repeat what the neighboring faces see,
    /// so that the shadow filter (5x5, plus the receiver normal offset) never has to read past the edge of a face.
    /// </summary>
    // Must match POINT_SHADOW_BORDER_TEXELS in lighting.slang
    constexpr uint32_t PointShadowBorderTexels = 4u;

    /// <summary>
    /// Distance of the near plane of the faces from the light, in world units. Objects that are entirely closer than this do not cast a shadow.
    /// The closer parts of larger objects still do, as the shadow pipelines clamp depth instead of clipping it.
    /// </summary>
    // Must match POINT_SHADOW_NEAR_PLANE in lighting.slang
    constexpr float PointShadowNearPlane = 0.05f;

    /// <summary>
    /// How much more important another light has to be before it takes the shadow of a light that already has one.
    /// </summary>
    constexpr float PointShadowKeepFactor = 1.25f;

    /// <summary>
    /// The matrices to render one face of a point light shadow with.
    /// </summary>
    struct PointShadowFace
    {
        mat4 view{};
        mat4 proj{};
        mat4 viewProj{};
    };

    /// <summary>
    /// A point light that wants to cast shadows.
    /// </summary>
    struct PointShadowCandidate
    {
        Entity entity{};
        uint32_t lightIndex{ 0u };          // Index into the point lights of this frame.
        vec3 positionWS{};
        float range{ 0.0f };
        float intensity{ 0.0f };            // Luminance of the light color * intensity.
    };

    /// <summary>
    /// Tangent of half the field of view of a face, which is slightly more than the 1 of a 90 degree face. See PointShadowBorderTexels.
    /// </summary>
    [[nodiscard]] float getPointShadowTanHalfFov(uint32_t resolution) noexcept;

    /// <summary>
    /// Near plane of the faces of a light. Only differs from PointShadowNearPlane for lights with a tiny range.
    /// </summary>
    [[nodiscard]] float getPointShadowNear(float range) noexcept;

    /// <summary>
    /// Creates the matrices of one face. The faces are aligned to the world axes, whatever the rotation of the light. Reverse-Z, with the far plane at the range.
    /// </summary>
    [[nodiscard]] PointShadowFace createPointShadowFace(vec3 positionWS, float range, uint32_t resolution, uint32_t faceIndex) noexcept;

    /// <summary>
    /// How much a light matters to the closest of the cameras: its intensity over the squared distance. 0 without any cameras.
    /// </summary>
    [[nodiscard]] float calculatePointShadowImportance(PointShadowCandidate const& candidate, std::span<vec3 const> cameraPositions) noexcept;

    /// <summary>
    /// Reduces the candidates to the most important ones, sorted from most to least important.
    /// </summary>
    /// <param name="candidates">Lights that want shadows. At most maxCount of them remain.</param>
    /// <param name="cameraPositions">Cameras that show shadows.</param>
    /// <param name="previous">Lights that had a shadow last frame. These are favored by PointShadowKeepFactor, so that similar lights do not keep taking it from each other.</param>
    void selectPointShadowLights(std::vector<PointShadowCandidate>& candidates, std::span<vec3 const> cameraPositions, std::span<Entity const> previous, uint32_t maxCount) noexcept;
}

#endif
