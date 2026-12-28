#include "litl-engine/render/passes/computeTestPass.hpp"

#include "litl-engine/objects/objectPool.hpp"
#include "litl-engine/objects/renderTexture.hpp"
#include "litl-renderer/renderer.hpp"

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

    bool ComputeTestPass::wantsView(RenderView const& view) const noexcept
    {
        return ComputePass::wantsView(view) && (view.renderTexture != nullptr) && view.renderTexture->getColorTextureHandle().isValid();
    }

    std::span<PassResourceUse const> ComputeTestPass::declareResources(RenderView const& view) noexcept
    {
        m_uses[0] = PassResourceUse{
            .texture = resolveTextureResource(view.renderTexture->getColorTextureHandle()),
            .access = PassResourceAccess::StorageReadWrite
        };

        return m_uses;
    }

    void ComputeTestPass::recordView(CommandBufferHandle commandBuffer, RenderView const& view, RenderPassContext const& context) noexcept
    {
        const TextureResourceHandle sceneColor = resolveTextureResource(view.renderTexture->getColorTextureHandle());

        if (!sceneColor.isValid())
        {
            return;
        }

        // The whole render texture, not the camera viewport: the viewport is only applied by CompositePass.
        const uint32_t w = view.renderTexture->getWidth();
        const uint32_t h = view.renderTexture->getHeight();

        const bool bound = bindTexture(
            commandBuffer,
            sceneColor,
            "g_Output"_sid,                 // Must match what is declared in the .slang
            TextureBindingView{
                .kind = TextureViewKind::MipStorage,
                .index = 0u,
                .layout = ImageLayoutType::General
            });

        const bool pushed = pushConstants(
            commandBuffer,
            ComputePushConstants<ComputeTestPassProperties>{
                .perFrameDataAddr = context.pushConstants.perFrameDataAddr,
                .perPassDataAddr = context.pushConstants.perPassDataAddr,
                .perPassArgs = ComputeTestPassProperties {
                    .outputWidth = w,
                    .outputHeight = h
                    }
            });

        if (bound && pushed)
        {
            dispatch2D(commandBuffer, w, h);
        }
    }
}
