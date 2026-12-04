#ifndef LITL_RENDERER_HANDLES_H__
#define LITL_RENDERER_HANDLES_H__

#include "litl-core/handles.hpp"

namespace litl
{
    struct CommandBufferHandleTag {};
    using CommandBufferHandle = Handle<CommandBufferHandleTag>;

    struct ComputePipelineHandleTag {};
    using ComputePipelineHandle = Handle<ComputePipelineHandleTag>;

    struct GraphicsPipelineHandleTag {};
    using GraphicsPipelineHandle = Handle<GraphicsPipelineHandleTag>;

    struct SamplerHandleTag {};
    using SamplerHandle = Handle<SamplerHandleTag>;

    struct ShaderModuleHandleTag {};
    using ShaderModuleHandle = Handle<ShaderModuleHandleTag>;

    struct TextureResourceHandleTag {};
    using TextureResourceHandle = Handle<TextureResourceHandleTag>;
}

LITL_STD_HASH_HANDLE(litl::CommandBufferHandle);
LITL_STD_HASH_HANDLE(litl::ComputePipelineHandle);
LITL_STD_HASH_HANDLE(litl::GraphicsPipelineHandle);
LITL_STD_HASH_HANDLE(litl::SamplerHandle);
LITL_STD_HASH_HANDLE(litl::ShaderModuleHandle);
LITL_STD_HASH_HANDLE(litl::TextureResourceHandle);

#endif