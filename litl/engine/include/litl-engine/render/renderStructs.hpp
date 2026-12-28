#ifndef LITL_ENGINE_RENDER_STRUCTS_H__
#define LITL_ENGINE_RENDER_STRUCTS_H__

#include <cstddef>
#include <cstdint>

#include "litl-core/math/types.hpp"
#include "litl-renderer/constants.hpp"

namespace litl
{
    /// <summary>
    /// Engine-provided data that is pertinent for the current frame.
    /// </summary>
    struct RenderPerFrameData
    {
        uint32_t frame = 0u;
        uint32_t frameIndex = 0u;
        float elapsedTime = 0.0f;
        float deltaTime = 0.0f;
    };

    /// <summary>
    /// Engine-provided data that is pertinent for the current render pass.
    /// If the view has TAA then the projection is jittered, and with it every matrix that contains it except prevViewProjMatrix. See RenderView::hasTaa.
    /// </summary>
    struct RenderPerPassData
    {
        mat4 viewMatrix{};
        mat4 projMatrix{};
        mat4 viewProjMatrix{};
        mat4 invViewMatrix{};
        mat4 invProjMatrix{};
        mat4 invViewProjMatrix{};
        vec4 cameraPosition{};
        vec2 viewportSize{};                // Pixels. The whole render target, not the camera viewport, which is only applied by CompositePass. 0 for shadow views.
        vec2 invViewportSize{};             // 1 / viewportSize. 0 for shadow views.
        uint64_t shadowDataAddr{};
        float exposure{ 1.0f };             // Linear multiplier applied by every shader that writes scene color. See applyExposure in input.slang.
        uint32_t padding{ 0u };
        mat4 prevViewProjMatrix{};           // Of the previous frame, and never jittered. That of this frame if the view has no TAA history, so that only objects have motion.
        uint64_t lightClustersAddr{};       // 0 if the view has no clusters. See LightClusters.
        uint64_t padding1{ 0ull };
    };

    // Must match PerPassData in input.slang. gbufferShader_tests.cpp compares every offset with the compiled shader.
    static_assert(sizeof(RenderPerPassData) == 512);
    static_assert(sizeof(RenderPerPassData) % 16 == 0);
    static_assert(offsetof(RenderPerPassData, cameraPosition) == 384);
    static_assert(offsetof(RenderPerPassData, shadowDataAddr) == 416);
    static_assert(offsetof(RenderPerPassData, prevViewProjMatrix) == 432);
    static_assert(offsetof(RenderPerPassData, lightClustersAddr) == 496);

    /// <summary>
    /// Engine-provided data that maps an instance id (SV_InstanceID) to a
    /// general GPU buffer index and material slot value.
    /// </summary>
    struct RenderInstanceData
    {
        uint32_t gpuIndex = 0u;
        uint32_t materialSlot = 0u;
    };

    /// <summary>
    /// Engine-provided push constants that points to the data map.
    /// </summary>
    struct RenderPushConstants
    {
        uint64_t perFrameDataAddr = 0ull;
        uint64_t perPassDataAddr = 0ull;
        uint64_t instanceDataAddr = 0ull;
        uint64_t worldMatricesAddr = 0ull;
        uint64_t materialPropertiesAddr = 0ull;
        uint64_t lightDataAddr = 0ull;
        uint64_t prevWorldMatricesAddr = 0ull;
    };

    // Must match PushConstants in input.slang. Only add to the end, as shaders that declare their own copy may leave out the last members.
    static_assert(sizeof(RenderPushConstants) == 56);
    static_assert(sizeof(RenderPushConstants) <= constants::MaxPushConstantSize);

    template<typename T>
    struct ComputePushConstants
    {
        uint64_t perFrameDataAddr = 0ull;
        uint64_t perPassDataAddr = 0ull;
        T perPassArgs;
    };
}

#endif