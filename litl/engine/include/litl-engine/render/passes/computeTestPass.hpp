#ifndef LITL_ENGINE_RENDER_COMPUTE_TEST_PASS_H__
#define LITL_ENGINE_RENDER_COMPUTE_TEST_PASS_H__

#include <array>

#include "litl-engine/render/passes/computePass.hpp"

namespace litl
{
    /// <summary>
    /// A temporary test compute pass. To be removed before the release of v0.5.
    /// Tints each qualifying camera's scene color in place, between ForwardTransparent and Composite, so the result is visible on screen.
    /// </summary>
    class ComputeTestPass : public ComputePass
    {
    public:

        ComputeTestPass() noexcept;

    protected:

        [[nodiscard]] bool wantsView(RenderView const& view) const noexcept override;
        std::span<PassResourceUse const> declareResources(RenderView const& view) noexcept override;
        void recordView(CommandBufferHandle commandBuffer, RenderView const& view, RenderPassContext const& context) noexcept override;

    private:

        std::array<PassResourceUse, 1u> m_uses{};
    };
}

#endif