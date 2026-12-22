#ifndef LITL_RENDERER_CONFIGURATION_H__
#define LITL_RENDERER_CONFIGURATION_H__

#include <cstdint>

#include "litl-core/constants.hpp"
#include "litl-renderer/rendererTypes.hpp"

namespace litl
{
    struct RendererDescriptorSetConfiguration
    {
        /// <summary>
        /// The number of descriptor sets stored in an individual descriptor pool.
        /// </summary>
        uint32_t setsPerPool = 64u;

        /// <summary>
        /// The number of Uniform Buffer Objects (UBO) per pool.
        /// </summary>
        uint32_t uboCount = 64u;

        /// <summary>
        /// The number of Shader Storage Buffer Objects (SSBO) per pool.
        /// </summary>
        uint32_t ssboCount = 256u;

        /// <summary>
        /// The number of sampled textures per pool.
        /// </summary>
        uint32_t textureCount = 256u;

        /// <summary>
        /// The number of samplers per pool.
        /// </summary>
        uint32_t samplerCount = 16u;
    };

    struct RendererConfiguration
    {
        /// <summary>
        /// The library used by the renderer backend.
        /// </summary>
        RendererBackendType rendererType = RendererBackendType::Vulkan;

        /// <summary>
        /// How many frames to have queued at a time. Suggested 1-2.
        /// </summary>
        uint32_t framesInFlight = 2;

        /// <summary>
        /// The size of the fixed portion of the staging buffer memory arena.
        /// This portion does not resize during application lifetime.
        /// </summary>
        uint32_t stagingBufferFixedSize = 32u * constants::bytes_to_megabyte;

        /// <summary>
        /// The size of the fixed portion of the staging texture memory arena.
        /// This portion does not resize during application lifetime.
        /// </summary>
        uint32_t stagingTextureFixedSize = 32u * constants::bytes_to_megabyte;

        /// <summary>
        /// The number of 2D texture slots in the global texture pool at descriptor set 0.
        /// </summary>
        uint32_t globalTexture2DPoolCapacity = 16384u;

        /// <summary>
        /// The number of 2D array texture slots in the global texture pool at descriptor set 1.
        /// </summary>
        uint32_t globalTexture2DArrayPoolCapacity = 512u;

        /// <summary>
        /// The number of 2D cube texture slots in the global texture pool at descriptor set 2.
        /// </summary>
        uint32_t globalTexture2DCubePoolCapacity = 512u;

        /// <summary>
        /// 
        /// </summary>
        RendererDescriptorSetConfiguration descriptorSet{};

        /// <summary>
        /// Should synchronization validation layer be turned on?
        /// </summary>
        bool enableSyncValidation{ true };

        /// <summary>
        /// Maximum number of GPU timestamp scopes (cmdBeginGpuScope / cmdEndGpuScope pairs) per frame. 0 disables GPU timestamps.
        /// Scopes past this are dropped with a warning.
        /// </summary>
        uint32_t maxGpuTimestampScopes{ 64u };

        void sanitize() noexcept;
    };
}

#endif