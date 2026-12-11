#include "litl-engine/render/passes/computeTestPass.hpp"

namespace litl
{
    namespace
    {
        struct ComputeTestPassProperties
        {
            uint32_t outputWidth{ 0u };
            uint32_t outputHeight{ 0u };
        };
    }

    ComputeTestPass::ComputeTestPass() noexcept
        : ComputePass("litl/shaders/computeTest", "computeMain", CameraFeatureFlagBits::Bloom)
    {

    }

    std::span<PassResourceUse const> ComputeTestPass::declareResources(RenderView const& view) noexcept
    {
        m_uses[0] = PassResourceUse{
            .texture = resolveTextureResource(view.targets->get(CameraTargetId::BloomChain)),
            .access = PassResourceAccess::StorageWrite,
            .stage = PipelineStageFlag::ComputeShader,
            .mipLevel = 0u,
            .mipCount = 1u,
            .discard = true             // Will be fully overwriting the texture, so prior contents do not matter.
        };

        return m_uses;
    }

    void ComputeTestPass::recordView(CommandBufferHandle commandBuffer, RenderView const& view, RenderPassContext const& context) noexcept
    {
        const uint32_t w = getCameraTargetExtent(view.targets->width, 1u);
        const uint32_t h = getCameraTargetExtent(view.targets->height, 1u);

        m_pRenderer->cmdBindTexture(
            commandBuffer, 
            m_uses[0].texture, 
            "_testCompute_target"_sid,
            TextureBindingView{
                .kind = TextureViewKind::MipStorage,
                .index = 0u,
                .layout = ImageLayoutType::General
            },
            PipelineBindType::Compute);

        pushConstants(
            commandBuffer,
            ComputePushConstants<ComputeTestPassProperties>{
                .perFrameDataAddr = context.pushConstants.perFrameDataAddr,
                .perPassDataAddr = context.pushConstants.perPassDataAddr,
                .perPassArgs = ComputeTestPassProperties {
                    .outputWidth = w,
                    .outputHeight = h
                    }
            });

        dispatch2D(commandBuffer, w, h);
    }
}