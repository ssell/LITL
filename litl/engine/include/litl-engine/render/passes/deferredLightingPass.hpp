#ifndef LITL_ENGINE_RENDER_DEFERRED_LIGHTING_PASS_H__
#define LITL_ENGINE_RENDER_DEFERRED_LIGHTING_PASS_H__

#include <array>

#include "litl-engine/render/passes/computePass.hpp"

namespace litl
{
    /// <summary>
    /// Shades the G-buffer into the scene color, for cameras with the Deferred feature. Runs after GBufferPass.
    /// Every pixel is written: those without a surface get the camera's clear color.
    ///
    /// Requires a render texture whose color format supports storage images. Views without one are skipped.
    /// </summary>
    class DeferredLightingPass : public ComputePass
    {
    public:

        DeferredLightingPass() noexcept;

    protected:

        [[nodiscard]] bool wantsView(RenderView const& view) const noexcept override;
        [[nodiscard]] std::span<PassResourceUse const> declareResources(RenderView const& view) noexcept override;
        void recordView(CommandBufferHandle commandBuffer, RenderView const& view, RenderPassContext const& context) noexcept override;

    private:

        // G-buffer targets, then scene depth, then scene color
        static constexpr std::size_t DepthIndex = GBufferTargets.size();
        static constexpr std::size_t OutputIndex = DepthIndex + 1u;

        std::array<PassResourceUse, OutputIndex + 1u> m_uses{};
    };
}

#endif
