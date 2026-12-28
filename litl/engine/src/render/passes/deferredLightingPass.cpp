#include "litl-engine/render/passes/deferredLightingPass.hpp"

#include "litl-core/logging/logging.hpp"
#include "litl-engine/objects/objectPool.hpp"
#include "litl-engine/objects/renderTexture.hpp"
#include "litl-renderer/renderer.hpp"

namespace litl
{
    namespace
    {
        // Must match DeferredLightingArgs in deferredLighting.slang
        struct DeferredLightingArgs
        {
            uint64_t lightDataAddr{ 0ull };
            uint32_t outputWidth{ 0u };
            uint32_t outputHeight{ 0u };
            color clearColor{};
            uint32_t debugView{ static_cast<uint32_t>(DebugView::None) };
            uint32_t hasSsao{ 0u };
        };

        static_assert(sizeof(DeferredLightingArgs) == 40u);
        static_assert(offsetof(DeferredLightingArgs, clearColor) == 16u);
        static_assert(offsetof(DeferredLightingArgs, debugView) == 32u);
        static_assert(offsetof(DeferredLightingArgs, hasSsao) == 36u);
        static_assert(offsetof(ComputePushConstants<DeferredLightingArgs>, perPassArgs) == 16u);

        // Entry N is the shader's name for GBufferTargets[N].
        constexpr std::array<StringId, GBufferTargets.size()> GBufferShaderNames{ "g_GBuffer0"_sid, "g_GBuffer1"_sid, "g_GBuffer2"_sid, "g_GBuffer3"_sid, "g_Velocity"_sid };
    }

    DeferredLightingPass::DeferredLightingPass() noexcept
        : ComputePass("litl/shaders/deferredLighting", "computeMain", CameraFeatureFlagBits::Deferred)
    {

    }

    bool DeferredLightingPass::supportsView(RenderView const& view) noexcept
    {
        if (!ComputePass::wantsView(view) || (view.renderTexture == nullptr))
        {
            return false;
        }

        const Texture* sceneColor = m_pObjectPool->getTexture(view.renderTexture->getColorTextureHandle());
        const Texture* sceneDepth = m_pObjectPool->getTexture(view.renderTexture->getDepthTextureHandle());

        if ((sceneColor == nullptr) || (sceneDepth == nullptr))
        {
            return false;
        }

        if ((sceneColor->getDescriptor().textureInfo.usage & TextureUsageFlagBits::Storage) != TextureUsageFlagBits::Storage)
        {
            if (!m_warnedUnsupportedFormat)
            {
                logWarning("A camera has the Deferred feature, but the color format of its render texture does not support storage images. It will be shaded forward.");
                m_warnedUnsupportedFormat = true;
            }

            return false;
        }

        return ensurePipelineExists();
    }

    bool DeferredLightingPass::wantsView(RenderView const& view) const noexcept
    {
        return view.shadingPath == ShadingPath::Deferred;
    }

    std::span<PassResourceUse const> DeferredLightingPass::declareResources(RenderView const& view) noexcept
    {
        for (std::size_t i = 0u; i < GBufferTargets.size(); ++i)
        {
            m_uses[i] = PassResourceUse{ .texture = resolveTextureResource(view.targets->get(GBufferTargets[i])), .access = PassResourceAccess::Sampled };
        }

        m_uses[DepthIndex] = PassResourceUse{
            .texture = resolveTextureResource(view.renderTexture->getDepthTextureHandle()),
            .access = PassResourceAccess::Sampled
        };

        m_uses[OutputIndex] = PassResourceUse{
            .texture = resolveTextureResource(view.renderTexture->getColorTextureHandle()),
            .access = PassResourceAccess::StorageWrite,
            .discard = true         // Every pixel is written
        };

        if (!view.hasSsao)
        {
            return std::span{ m_uses }.first<SsaoIndex>();
        }

        m_uses[SsaoIndex] = PassResourceUse{
            .texture = resolveTextureResource(view.targets->get(CameraTargetId::SsaoBlurred)),
            .access = PassResourceAccess::Sampled
        };

        m_uses[SsaoDepthIndex] = PassResourceUse{
            .texture = resolveTextureResource(view.targets->get(CameraTargetId::HalfDepth)),
            .access = PassResourceAccess::Sampled
        };

        return m_uses;
    }

    void DeferredLightingPass::recordView(CommandBufferHandle commandBuffer, RenderView const& view, RenderPassContext const& context) noexcept
    {
        // m_uses was filled by declareResources for this view.
        constexpr TextureBindingView sampledView{ .layout = ImageLayoutType::ShaderReadOnly };

        bool ready = true;

        for (std::size_t i = 0u; i < GBufferTargets.size(); ++i)
        {
            ready &= bindTexture(commandBuffer, m_uses[i].texture, GBufferShaderNames[i], sampledView);
        }

        ready &= bindTexture(commandBuffer, m_uses[DepthIndex].texture, "g_Depth"_sid, sampledView);
        ready &= bindTexture(commandBuffer, m_uses[OutputIndex].texture, "g_Output"_sid, TextureBindingView{ .kind = TextureViewKind::MipStorage, .index = 0u, .layout = ImageLayoutType::General });

        // Something has to be bound even if the shader does not read it.
        ready &= bindTexture(commandBuffer, m_uses[view.hasSsao ? SsaoIndex : DepthIndex].texture, "g_Ssao"_sid, sampledView);
        ready &= bindTexture(commandBuffer, m_uses[view.hasSsao ? SsaoDepthIndex : DepthIndex].texture, "g_SsaoDepth"_sid, sampledView);

        // The whole render texture, not the camera viewport: the viewport is only applied by CompositePass.
        const uint32_t width = view.renderTexture->getWidth();
        const uint32_t height = view.renderTexture->getHeight();

        ready &= pushConstants(commandBuffer, ComputePushConstants<DeferredLightingArgs>{
            .perFrameDataAddr = context.pushConstants.perFrameDataAddr,
            .perPassDataAddr = view.perPassDataAddr,
            .perPassArgs = DeferredLightingArgs{
                .lightDataAddr = context.pushConstants.lightDataAddr,
                .outputWidth = width,
                .outputHeight = height,
                .clearColor = view.getExposedClearColor(),
                .debugView = static_cast<uint32_t>(view.debugView),
                .hasSsao = view.hasSsao ? 1u : 0u
            }
        });

        if (ready)
        {
            dispatch2D(commandBuffer, width, height);
        }
    }
}
