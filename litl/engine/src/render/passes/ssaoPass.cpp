#include "litl-engine/render/passes/ssaoPass.hpp"

#include <cstddef>

#include "litl-engine/objects/objectPool.hpp"
#include "litl-engine/objects/renderTexture.hpp"
#include "litl-renderer/renderer.hpp"

namespace litl
{
    namespace
    {
        // Must match the SsaoMode constants in ssao.slang
        enum class SsaoMode : uint32_t
        {
            DownsampleDepth = 0u,
            Occlusion = 1u,
            Blur = 2u
        };

        // Must match SsaoArgs in ssao.slang
        struct SsaoArgs
        {
            uint32_t outputWidth{ 0u };
            uint32_t outputHeight{ 0u };
            SsaoMode mode{ SsaoMode::DownsampleDepth };
            float radius{ 0.0f };
            float intensity{ 0.0f };
            uint32_t animateNoise{ 0u };
        };

        static_assert(sizeof(SsaoArgs) == 24u);
        static_assert(offsetof(SsaoArgs, mode) == 8u);
        static_assert(offsetof(SsaoArgs, animateNoise) == 20u);
        static_assert(offsetof(ComputePushConstants<SsaoArgs>, perPassArgs) == 16u);
    }

    SsaoPass::SsaoPass() noexcept
        : ComputePass("litl/shaders/ssao", "computeMain", CameraFeatureFlagBits::Ssao)
    {

    }

    bool SsaoPass::supportsView(RenderView const& view) noexcept
    {
        return ComputePass::wantsView(view) &&
               (view.shadingPath == ShadingPath::Deferred) &&
               ((view.debugView == DebugView::None) || (view.debugView == DebugView::Ssao)) &&
               (view.ssao.intensity > 0.0f) &&
               ensurePipelineExists();
    }

    bool SsaoPass::wantsView(RenderView const& view) const noexcept
    {
        return view.hasSsao;
    }

    void SsaoPass::setUses(TextureResourceHandle depth, TextureResourceHandle input, TextureResourceHandle output) noexcept
    {
        m_uses[DepthIndex] = PassResourceUse{ .texture = depth, .access = PassResourceAccess::Sampled };
        m_uses[InputIndex] = PassResourceUse{ .texture = input, .access = PassResourceAccess::Sampled };
        m_uses[OutputIndex] = PassResourceUse{ .texture = output, .access = PassResourceAccess::StorageWrite, .discard = true };
    }

    std::span<PassResourceUse const> SsaoPass::declareResources(RenderView const& view) noexcept
    {
        // The shader does not read the normals in this first dispatch, but something has to be bound.
        setUses(
            resolveTextureResource(view.renderTexture->getDepthTextureHandle()),
            resolveTextureResource(view.targets->get(CameraTargetId::GBuffer1)),
            resolveTextureResource(view.targets->get(CameraTargetId::HalfDepth)));

        return m_uses;
    }

    void SsaoPass::recordView(CommandBufferHandle commandBuffer, RenderView const& view, RenderPassContext const& context) noexcept
    {
        const Texture* halfDepth = m_pObjectPool->getTexture(view.targets->get(CameraTargetId::HalfDepth));

        if (halfDepth == nullptr)
        {
            return;
        }

        const uint32_t width = halfDepth->getWidth();
        const uint32_t height = halfDepth->getHeight();

        // Records one dispatch for the textures in m_uses.
        const auto dispatchMode = [&](SsaoMode mode) noexcept -> bool
        {
            constexpr TextureBindingView sampledView{ .layout = ImageLayoutType::ShaderReadOnly };

            bool ready = bindTexture(commandBuffer, m_uses[DepthIndex].texture, "g_Depth"_sid, sampledView);
            ready &= bindTexture(commandBuffer, m_uses[InputIndex].texture, "g_Input"_sid, sampledView);
            ready &= bindTexture(commandBuffer, m_uses[OutputIndex].texture, "g_Output"_sid, TextureBindingView{ .kind = TextureViewKind::MipStorage, .index = 0u, .layout = ImageLayoutType::General });

            ready &= pushConstants(commandBuffer, ComputePushConstants<SsaoArgs>{
                .perFrameDataAddr = context.pushConstants.perFrameDataAddr,
                .perPassDataAddr = view.perPassDataAddr,
                .perPassArgs = SsaoArgs{
                    .outputWidth = width,
                    .outputHeight = height,
                    .mode = mode,
                    .radius = view.ssao.radius,
                    .intensity = view.ssao.intensity,
                    .animateNoise = view.hasTaa ? 1u : 0u
                }
            });

            if (ready)
            {
                dispatch2D(commandBuffer, width, height);
            }

            return ready;
        };

        // m_uses was filled by declareResources for this view, and its barriers were issued.
        if (!dispatchMode(SsaoMode::DownsampleDepth))
        {
            return;
        }

        setUses(
            halfDepth->getTextureResourceHandle(),
            resolveTextureResource(view.targets->get(CameraTargetId::GBuffer1)),
            resolveTextureResource(view.targets->get(CameraTargetId::SsaoRaw)));

        issueBarriers(context, m_uses);

        if (!dispatchMode(SsaoMode::Occlusion))
        {
            return;
        }

        setUses(
            halfDepth->getTextureResourceHandle(),
            resolveTextureResource(view.targets->get(CameraTargetId::SsaoRaw)),
            resolveTextureResource(view.targets->get(CameraTargetId::SsaoBlurred)));

        issueBarriers(context, m_uses);
        dispatchMode(SsaoMode::Blur);
    }
}
