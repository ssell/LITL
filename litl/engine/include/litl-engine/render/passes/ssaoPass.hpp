#ifndef LITL_ENGINE_RENDER_SSAO_PASS_H__
#define LITL_ENGINE_RENDER_SSAO_PASS_H__

#include <array>

#include "litl-engine/render/passes/computePass.hpp"

namespace litl
{
    /// <summary>
    /// Screen-space ambient occlusion (GTAO) for camera views with the Ssao feature. Runs after GBufferPass and before DeferredLightingPass.
    /// Stores the view depth of every other pixel in HalfDepth, calculates the occlusion from that and the G-buffer normals, and then blurs away the noise.
    /// The result is in SsaoBlurred, at half resolution: 1 = all ambient light reaches the pixel, 0 = none does.
    /// </summary>
    class SsaoPass : public ComputePass
    {
    public:

        SsaoPass() noexcept;

        /// <summary>
        /// Returns true if the view gets SSAO this frame. It needs the Ssao feature, to be on the Deferred shading path, an intensity above zero,
        /// and the SSAO shader to have finished loading. Views that show another debug view never do. The RenderManager uses this to set RenderView::hasSsao.
        /// </summary>
        [[nodiscard]] bool supportsView(RenderView const& view) noexcept;

    protected:

        [[nodiscard]] bool wantsView(RenderView const& view) const noexcept override;
        [[nodiscard]] std::span<PassResourceUse const> declareResources(RenderView const& view) noexcept override;
        void recordView(CommandBufferHandle commandBuffer, RenderView const& view, RenderPassContext const& context) noexcept override;

    private:

        static constexpr std::size_t DepthIndex = 0u;
        static constexpr std::size_t InputIndex = 1u;
        static constexpr std::size_t OutputIndex = 2u;

        /// <summary>
        /// Fills m_uses for a dispatch that reads two textures and overwrites a third.
        /// </summary>
        void setUses(TextureResourceHandle depth, TextureResourceHandle input, TextureResourceHandle output) noexcept;

        std::array<PassResourceUse, 3u> m_uses{};       // Of the next dispatch
    };
}

#endif
