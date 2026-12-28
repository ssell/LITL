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
            Downsample = 1u             // Mip to mip
        };

        // Must match BloomArgs in bloom.slang
        struct BloomArgs
        {
            uint32_t outputWidth{ 0u };
            uint32_t outputHeight{ 0u };
            float sourceTexelWidth{ 0.0f };
            float sourceTexelHeight{ 0.0f };
            BloomMode mode{ BloomMode::Downsample };
        };

        static_assert(sizeof(BloomArgs) == 20u);
        static_assert(offsetof(BloomArgs, sourceTexelWidth) == 8u);
        static_assert(offsetof(BloomArgs, mode) == 16u);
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

    bool BloomPass::wantsView(RenderView const& view) const noexcept
    {
        return ComputePass::wantsView(view) &&
               (view.debugView == DebugView::None) &&
               (view.renderTexture != nullptr) &&
               view.renderTexture->getColorTextureHandle().isValid();
    }

    void BloomPass::setUses(TextureResourceHandle source, uint32_t sourceMip, TextureResourceHandle output, uint32_t outputMip) noexcept
    {
        m_uses[SourceIndex] = PassResourceUse{
            .texture = source,
            .access = PassResourceAccess::Sampled,
            .mipLevel = sourceMip
        };

        m_uses[OutputIndex] = PassResourceUse{
            .texture = output,
            .access = PassResourceAccess::StorageWrite,
            .mipLevel = outputMip,
            .discard = true         // Every pixel is written
        };
    }

    std::span<PassResourceUse const> BloomPass::declareResources(RenderView const& view) noexcept
    {
        // Only what the first dispatch needs. recordView issues the barriers of the ones after it.
        setUses(
            resolveTextureResource(view.renderTexture->getColorTextureHandle()), 0u,
            resolveTextureResource(view.targets->get(CameraTargetId::BloomChain)), 0u);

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

        // The whole render texture, not the camera viewport: the viewport is only applied by CompositePass.
        uint32_t sourceWidth = view.renderTexture->getWidth();
        uint32_t sourceHeight = view.renderTexture->getHeight();

        for (uint32_t mip = 0u; mip < mipCount; ++mip)
        {
            if (mip > 0u)
            {
                setUses(chainResource, mip - 1u, chainResource, mip);
                issueBarriers(context, m_uses);
            }

            const uint32_t outputWidth = getMipExtent(chainWidth, mip);
            const uint32_t outputHeight = getMipExtent(chainHeight, mip);

            bool ready = bindTexture(commandBuffer, m_uses[SourceIndex].texture, "g_Source"_sid, TextureBindingView{
                .kind = TextureViewKind::MipSampled,
                .index = m_uses[SourceIndex].mipLevel,
                .layout = ImageLayoutType::ShaderReadOnly
            });

            ready &= bindTexture(commandBuffer, m_uses[OutputIndex].texture, "g_Output"_sid, TextureBindingView{
                .kind = TextureViewKind::MipStorage,
                .index = m_uses[OutputIndex].mipLevel,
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
                    .mode = (mip == 0u) ? BloomMode::DownsampleScene : BloomMode::Downsample
                }
            });

            if (!ready)
            {
                return;     // Each mip is made from the one before it
            }

            dispatch2D(commandBuffer, outputWidth, outputHeight);

            sourceWidth = outputWidth;
            sourceHeight = outputHeight;
        }
    }
}
