#include "litl-engine/render/passes/computeTestPass.hpp"

#include "litl-engine/objects/objectPool.hpp"
#include "litl-engine/objects/renderTexture.hpp"
#include "litl-renderer/commands/pipelineBarrierCommand.hpp"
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

        /// <summary>
        /// Color → General. The forward passes left the scene color as a color attachment; the shader reads and writes it as a storage image.
        /// </summary>
        constexpr PipelineBarrierCommand BarrierColorToStorage{
            .fromLayout = ImageLayoutType::Color,
            .toLayout = ImageLayoutType::General,
            .sourceAccess = ImageAccessFlagBits::ColorWrite,
            .destAccess = ImageAccessFlagBits::ShaderStorageRead | ImageAccessFlagBits::ShaderStorageWrite,
            .sourceStage = PipelineStageFlagBits::ColorAttachmentOutput,
            .destStage = PipelineStageFlagBits::ComputeShader
        };

        /// <summary>
        /// General → Color. Puts the scene color back the way the forward passes left it, so BlitPass's
        /// Color → ShaderReadOnly barrier stays correct. Its source stage (ColorAttachmentOutput) chains with this barrier's dest stage.
        /// </summary>
        constexpr PipelineBarrierCommand BarrierStorageToColor{
            .fromLayout = ImageLayoutType::General,
            .toLayout = ImageLayoutType::Color,
            .sourceAccess = ImageAccessFlagBits::ShaderStorageWrite,
            .destAccess = ImageAccessFlagBits::ColorRead | ImageAccessFlagBits::ColorWrite,
            .sourceStage = PipelineStageFlagBits::ComputeShader,
            .destStage = PipelineStageFlagBits::ColorAttachmentOutput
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

    std::span<PassResourceUse const> ComputeTestPass::declareResources([[maybe_unused]] RenderView const& view) noexcept
    {
        // The scene color is not in the ResourceStateTracker: the graphics passes move it between layouts with fixed preset barriers.
        // So this pass issues its own barriers in recordView and declares nothing here.
        return {};
    }

    void ComputeTestPass::recordView(CommandBufferHandle commandBuffer, RenderView const& view, RenderPassContext const& context) noexcept
    {
        const TextureResourceHandle sceneColor = resolveTextureResource(view.renderTexture->getColorTextureHandle());

        if (!sceneColor.isValid())
        {
            return;
        }

        // The whole render texture, not the camera viewport: the viewport is only applied when blitting.
        const uint32_t w = view.renderTexture->getWidth();
        const uint32_t h = view.renderTexture->getHeight();

        m_pRenderer->cmdPipelineBarrier(commandBuffer, PipelineBarrierCommand::copyWithTexture(BarrierColorToStorage, sceneColor, 0u, 1u));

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

        // Always restore the layout, even if nothing was dispatched, so BlitPass's barrier matches.
        m_pRenderer->cmdPipelineBarrier(commandBuffer, PipelineBarrierCommand::copyWithTexture(BarrierStorageToColor, sceneColor, 0u, 1u));
    }
}
