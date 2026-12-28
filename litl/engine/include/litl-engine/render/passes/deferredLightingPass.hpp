#ifndef LITL_ENGINE_RENDER_DEFERRED_LIGHTING_PASS_H__
#define LITL_ENGINE_RENDER_DEFERRED_LIGHTING_PASS_H__

#include <array>

#include "litl-engine/render/passes/computePass.hpp"

namespace litl
{
    /// <summary>
    /// Shades the G-buffer into the scene color, for views on the Deferred shading path. Runs after GBufferPass.
    /// Every pixel is written: those without a surface get the camera's clear color.
    /// </summary>
    class DeferredLightingPass : public ComputePass
    {
    public:

        DeferredLightingPass() noexcept;

        /// <summary>
        /// Returns true if the view can be shaded deferred this frame. It needs the Deferred feature, a render texture whose color format
        /// supports storage images, and the lighting shader to have finished loading. The RenderManager uses this to set RenderView::shadingPath.
        /// </summary>
        [[nodiscard]] bool supportsView(RenderView const& view) noexcept;

    protected:

        [[nodiscard]] bool wantsView(RenderView const& view) const noexcept override;
        [[nodiscard]] std::span<PassResourceUse const> declareResources(RenderView const& view) noexcept override;
        void recordView(CommandBufferHandle commandBuffer, RenderView const& view, RenderPassContext const& context) noexcept override;

    private:

        // G-buffer targets, then scene depth, then scene color, then SSAO and its depth if the view has it
        static constexpr std::size_t DepthIndex = GBufferTargets.size();
        static constexpr std::size_t OutputIndex = DepthIndex + 1u;
        static constexpr std::size_t SsaoIndex = OutputIndex + 1u;
        static constexpr std::size_t SsaoDepthIndex = SsaoIndex + 1u;

        std::array<PassResourceUse, SsaoDepthIndex + 1u> m_uses{};
        bool m_warnedUnsupportedFormat{ false };
    };
}

#endif
