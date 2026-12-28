#ifndef LITL_ENGINE_RENDER_BLOOM_PASS_H__
#define LITL_ENGINE_RENDER_BLOOM_PASS_H__

#include <array>

#include "litl-engine/render/passes/computePass.hpp"

namespace litl
{
    /// <summary>
    /// Blurs the scene color into the BloomChain, for camera views with the Bloom feature. Runs after everything that writes scene color.
    /// Downsamples the scene into the first mip, and then each mip into the next. There is no brightness threshold.
    /// Then upsamples from the smallest mip back up, blending each into the one before it, which leaves the result in the first mip.
    /// </summary>
    class BloomPass : public ComputePass
    {
    public:

        BloomPass() noexcept;

        /// <summary>
        /// Returns true if the view gets bloom this frame. It needs the Bloom feature, an intensity above zero, and the bloom shader to have
        /// finished loading. Views that show a debug view never do. The RenderManager uses this to set RenderView::hasBloom.
        /// </summary>
        [[nodiscard]] bool supportsView(RenderView const& view) noexcept;

    protected:

        [[nodiscard]] bool wantsView(RenderView const& view) const noexcept override;
        [[nodiscard]] std::span<PassResourceUse const> declareResources(RenderView const& view) noexcept override;
        void recordView(CommandBufferHandle commandBuffer, RenderView const& view, RenderPassContext const& context) noexcept override;

    private:

        static constexpr std::size_t SourceIndex = 0u;
        static constexpr std::size_t OutputIndex = 1u;

        /// <summary>
        /// Fills m_uses for a dispatch that reads one mip and writes another. The output is either StorageWrite, which overwrites it, or StorageReadWrite.
        /// </summary>
        void setUses(TextureResourceHandle source, uint32_t sourceMip, TextureResourceHandle output, uint32_t outputMip, PassResourceAccess outputAccess) noexcept;

        std::array<PassResourceUse, 2u> m_uses{};       // Of the next dispatch
    };
}

#endif
