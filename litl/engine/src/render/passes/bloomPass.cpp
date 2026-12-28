#include "litl-engine/render/passes/bloomPass.hpp"

#include <algorithm>
#include <cstddef>

#include "litl-engine/objects/objectPool.hpp"
#include "litl-engine/objects/renderTexture.hpp"
#include "litl-renderer/renderer.hpp"

namespace litl
{
    namespace
    {
        // Must match the BloomMode constants in bloom.slang
        enum class BloomMode : uint32_t
        {
            DownsampleScene = 0u,       // Scene color to the first mip. Also removes invalid values and suppresses fireflies.
            Downsample = 1u,            // Mip to the next smaller mip
            Upsample = 2u               // Mip into the next larger mip, blended with what is there
        };

        // Must match BloomArgs in bloom.slang
        struct BloomArgs
        {
            uint32_t outputWidth{ 0u };
            uint32_t outputHeight{ 0u };
            float sourceTexelWidth{ 0.0f };
            float sourceTexelHeight{ 0.0f };
            BloomMode mode{ BloomMode::Downsample };
            float radius{ 0.0f };           // Only used by Upsample
        };

        static_assert(sizeof(BloomArgs) == 24u);
        static_assert(offsetof(BloomArgs, sourceTexelWidth) == 8u);
        static_assert(offsetof(BloomArgs, mode) == 16u);
        static_assert(offsetof(BloomArgs, radius) == 20u);
        static_assert(offsetof(ComputePushConstants<BloomArgs>, perPassArgs) == 16u);

        [[nodiscard]] constexpr uint32_t getMipExtent(uint32_t extent, uint32_t mip) noexcept
        {
            return std::max(extent >> mip, 1u);
        }
    }

    BloomPass::BloomPass() noexcept
        : ComputePass("litl/shaders/bloom", "computeMain", CameraFeatureFlagBits::Bloom)
    {

    }

    bool BloomPass::supportsView(RenderView const& view) noexcept
    {
        return ComputePass::wantsView(view) &&
               (view.debugView == DebugView::None) &&
               (view.bloom.intensity > 0.0f) &&
               (view.renderTexture != nullptr) &&
               view.renderTexture->getColorTextureHandle().isValid() &&
               ensurePipelineExists();
    }

    bool BloomPass::wantsView(RenderView const& view) const noexcept
    {
        return view.hasBloom;
    }

    void BloomPass::setUses(TextureResourceHandle source, uint32_t sourceMip, TextureResourceHandle output, uint32_t outputMip, PassResourceAccess outputAccess) noexcept
    {
        m_uses[SourceIndex] = PassResourceUse{
            .texture = source,
            .access = PassResourceAccess::Sampled,
            .mipLevel = sourceMip
        };

        m_uses[OutputIndex] = PassResourceUse{
            .texture = output,
            .access = outputAccess,
            .mipLevel = outputMip,
            .discard = (outputAccess == PassResourceAccess::StorageWrite)       // Every pixel is written
        };
    }

    std::span<PassResourceUse const> BloomPass::declareResources(RenderView const& view) noexcept
    {
        // Only what the first dispatch needs. recordView issues the barriers of the ones after it.
        setUses(
            resolveTextureResource(view.renderTexture->getColorTextureHandle()), 0u,
            resolveTextureResource(view.targets->get(CameraTargetId::BloomChain)), 0u,
            PassResourceAccess::StorageWrite);

        return m_uses;
    }

    void BloomPass::recordView(CommandBufferHandle commandBuffer, RenderView const& view, RenderPassContext const& context) noexcept
    {
        const Texture* chain = m_pObjectPool->getTexture(view.targets->get(CameraTargetId::BloomChain));

        if (chain == nullptr)
        {
            return;
        }

        const TextureResourceHandle chainResource = chain->getTextureResourceHandle();
        const uint32_t chainWidth = chain->getWidth();
        const uint32_t chainHeight = chain->getHeight();
        const uint32_t mipCount = getBloomMipCount(chainHeight, chain->getDescriptor().textureInfo.mipLevels);
        const float smallestMipWeight = getBloomSmallestMipWeight(chainHeight, mipCount);

        // The whole render texture, not the camera viewport: the viewport is only applied by CompositePass.
        const uint32_t sceneWidth = view.renderTexture->getWidth();
        const uint32_t sceneHeight = view.renderTexture->getHeight();

        // Records one dispatch for the textures and mips in m_uses.
        const auto dispatchMip = [&](BloomMode mode, uint32_t sourceWidth, uint32_t sourceHeight, float radius) noexcept -> bool
        {
            const uint32_t outputMip = m_uses[OutputIndex].mipLevel;
            const uint32_t outputWidth = getMipExtent(chainWidth, outputMip);
            const uint32_t outputHeight = getMipExtent(chainHeight, outputMip);

            bool ready = bindTexture(commandBuffer, m_uses[SourceIndex].texture, "g_Source"_sid, TextureBindingView{
                .kind = TextureViewKind::MipSampled,
                .index = m_uses[SourceIndex].mipLevel,
                .layout = ImageLayoutType::ShaderReadOnly
            });

            ready &= bindTexture(commandBuffer, m_uses[OutputIndex].texture, "g_Output"_sid, TextureBindingView{
                .kind = TextureViewKind::MipStorage,
                .index = outputMip,
                .layout = ImageLayoutType::General
            });

            ready &= pushConstants(commandBuffer, ComputePushConstants<BloomArgs>{
                .perFrameDataAddr = context.pushConstants.perFrameDataAddr,
                .perPassDataAddr = view.perPassDataAddr,
                .perPassArgs = BloomArgs{
                    .outputWidth = outputWidth,
                    .outputHeight = outputHeight,
                    .sourceTexelWidth = 1.0f / static_cast<float>(std::max(sourceWidth, 1u)),
                    .sourceTexelHeight = 1.0f / static_cast<float>(std::max(sourceHeight, 1u)),
                    .mode = mode,
                    .radius = radius
                }
            });

            if (ready)
            {
                dispatch2D(commandBuffer, outputWidth, outputHeight);
            }

            return ready;
        };

        // Each mip is made from the one before it, so nothing after a failed dispatch would be valid.
        // The barriers of the first dispatch were already issued for declareResources.
        if (!dispatchMip(BloomMode::DownsampleScene, sceneWidth, sceneHeight, 0.0f))
        {
            return;
        }

        for (uint32_t mip = 1u; mip < mipCount; ++mip)
        {
            setUses(chainResource, mip - 1u, chainResource, mip, PassResourceAccess::StorageWrite);
            issueBarriers(context, m_uses);

            if (!dispatchMip(BloomMode::Downsample, getMipExtent(chainWidth, mip - 1u), getMipExtent(chainHeight, mip - 1u), 0.0f))
            {
                return;
            }
        }

        for (uint32_t mip = mipCount - 1u; mip > 0u; --mip)
        {
            // Only the smallest mip has its own weight. The others already contain the blurs of the mips below them.
            const float radius = view.bloom.radius * ((mip == (mipCount - 1u)) ? smallestMipWeight : 1.0f);

            setUses(chainResource, mip, chainResource, mip - 1u, PassResourceAccess::StorageReadWrite);
            issueBarriers(context, m_uses);

            if (!dispatchMip(BloomMode::Upsample, getMipExtent(chainWidth, mip), getMipExtent(chainHeight, mip), radius))
            {
                return;
            }
        }
    }
}
