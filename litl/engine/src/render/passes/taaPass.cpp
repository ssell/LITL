#include "litl-engine/render/passes/taaPass.hpp"

#include <cstddef>

#include "litl-engine/objects/objectPool.hpp"
#include "litl-engine/objects/renderTexture.hpp"
#include "litl-engine/render/renderManager.hpp"
#include "litl-renderer/renderer.hpp"

namespace litl
{
    namespace
    {
        // Must match TaaArgs in taa.slang
        struct TaaArgs
        {
            mat4 reprojection{ mat4::identity() };
            uint32_t outputWidth{ 0u };
            uint32_t outputHeight{ 0u };
            float historyExposureScale{ 1.0f };
            uint32_t historyValid{ 0u };
            uint32_t hasVelocity{ 0u };
            uint32_t padding{ 0u };
        };

        static_assert(sizeof(TaaArgs) == 88u);
        static_assert(offsetof(TaaArgs, outputWidth) == 64u);
        static_assert(offsetof(TaaArgs, historyExposureScale) == 72u);
        static_assert(offsetof(TaaArgs, historyValid) == 76u);
        static_assert(offsetof(TaaArgs, hasVelocity) == 80u);
        static_assert(offsetof(ComputePushConstants<TaaArgs>, perPassArgs) == 16u);

        /// <summary>
        /// Velocity is part of the G-buffer, so its contents are only from this frame if the G-buffer was drawn.
        /// </summary>
        [[nodiscard]] bool hasVelocity(RenderView const& view) noexcept
        {
            return view.shadingPath == ShadingPath::Deferred;
        }
    }

    TaaPass::TaaPass() noexcept
        : ComputePass("litl/shaders/taa", "computeMain", CameraFeatureFlagBits::Taa)
    {

    }

    void TaaPass::setup(ServiceProvider& services, RenderManager& renderManager, ObjectPool& objectPool) noexcept
    {
        ComputePass::setup(services, renderManager, objectPool);
        m_pRenderManager = &renderManager;
    }

    bool TaaPass::supportsView(RenderView const& view) noexcept
    {
        return ComputePass::wantsView(view) &&
               (view.debugView == DebugView::None) &&
               (view.renderTexture != nullptr) &&
               view.renderTexture->getColorTextureHandle().isValid() &&
               view.renderTexture->getDepthTextureHandle().isValid() &&
               view.targets->getHistoryCurrent().isValid() &&
               view.targets->getHistoryPrevious().isValid() &&
               ensurePipelineExists();
    }

    bool TaaPass::wantsView(RenderView const& view) const noexcept
    {
        return view.hasTaa;
    }

    std::span<PassResourceUse const> TaaPass::declareResources(RenderView const& view) noexcept
    {
        m_uses[SceneColorIndex] = PassResourceUse{
            .texture = resolveTextureResource(view.renderTexture->getColorTextureHandle()),
            .access = PassResourceAccess::Sampled
        };

        m_uses[DepthIndex] = PassResourceUse{
            .texture = resolveTextureResource(view.renderTexture->getDepthTextureHandle()),
            .access = PassResourceAccess::Sampled
        };

        // Also if there is no valid history. The shader does not read it then, but it has to be bound to something.
        m_uses[HistoryIndex] = PassResourceUse{
            .texture = resolveTextureResource(view.targets->getHistoryPrevious()),
            .access = PassResourceAccess::Sampled
        };

        m_uses[OutputIndex] = PassResourceUse{
            .texture = resolveTextureResource(view.targets->getHistoryCurrent()),
            .access = PassResourceAccess::StorageWrite,
            .discard = true         // Every pixel is written
        };

        if (!hasVelocity(view))
        {
            return std::span{ m_uses }.first<VelocityIndex>();
        }

        m_uses[VelocityIndex] = PassResourceUse{
            .texture = resolveTextureResource(view.targets->get(CameraTargetId::Velocity)),
            .access = PassResourceAccess::Sampled
        };

        return m_uses;
    }

    void TaaPass::recordView(CommandBufferHandle commandBuffer, RenderView const& view, RenderPassContext const& context) noexcept
    {
        // m_uses was filled by declareResources for this view.
        constexpr TextureBindingView sampledView{ .layout = ImageLayoutType::ShaderReadOnly };

        bool ready = bindTexture(commandBuffer, m_uses[SceneColorIndex].texture, "g_SceneColor"_sid, sampledView);
        ready &= bindTexture(commandBuffer, m_uses[DepthIndex].texture, "g_Depth"_sid, sampledView);
        ready &= bindTexture(commandBuffer, m_uses[HistoryIndex].texture, "g_History"_sid, sampledView);
        ready &= bindTexture(commandBuffer, m_uses[OutputIndex].texture, "g_Output"_sid, TextureBindingView{ .kind = TextureViewKind::MipStorage, .index = 0u, .layout = ImageLayoutType::General });

        // Something has to be bound even if the shader does not read it.
        ready &= bindTexture(commandBuffer, m_uses[hasVelocity(view) ? VelocityIndex : DepthIndex].texture, "g_Velocity"_sid, sampledView);

        // The whole render texture, not the camera viewport: the viewport is only applied by CompositePass.
        const uint32_t width = view.renderTexture->getWidth();
        const uint32_t height = view.renderTexture->getHeight();

        ready &= pushConstants(commandBuffer, ComputePushConstants<TaaArgs>{
            .perFrameDataAddr = context.pushConstants.perFrameDataAddr,
            .perPassDataAddr = view.perPassDataAddr,
            .perPassArgs = TaaArgs{
                .reprojection = view.taa.reprojection,
                .outputWidth = width,
                .outputHeight = height,
                .historyExposureScale = view.taa.historyExposureScale,
                .historyValid = view.taa.historyValid ? 1u : 0u,
                .hasVelocity = hasVelocity(view) ? 1u : 0u
            }
        });

        if (ready)
        {
            dispatch2D(commandBuffer, width, height);
            m_pRenderManager->markCameraHistoryWritten({}, view.camera, view.view.viewProjMat, view.exposure);
        }
    }
}
