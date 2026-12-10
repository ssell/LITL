#ifndef LITL_ENGINE_RENDER_PASS_RESOURCE_USE_H__
#define LITL_ENGINE_RENDER_PASS_RESOURCE_USE_H__

#include "litl-renderer/renderer.hpp"

namespace litl
{
    enum class PassResourceAccess : uint8_t
    {
        Unknown = 0u,
        Sampled,                // ShaderReadOnly, ShaderSampledRead
        StorageRead,            // General, ShaderStorageRead
        StorageWrite,           // General, ShaderStorageWrite
        StorageReadWrite,       // General, both
        ColorAttachment,        // Color, ColorWrite (+ ColorRead when loading)
        DepthAttachment,        // DepthStencil, DSRead | DSWrite
        DepthReadOnly,          // DepthStencilReadOnly, DSRead
        Count
    };

    struct PassResourceUse
    {
        TextureResourceHandle texture{};
        PassResourceAccess access{};
        PipelineStageFlag stage{};

        uint32_t mipLevel{ 0u };
        uint32_t mipCount{ 1u };
        bool discard{ false };              // Contents not needed (fromLayout = Undefined)
    };
}

#endif