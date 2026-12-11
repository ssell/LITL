#ifndef LITL_ENGINE_RENDER_COMPUTE_TEST_PASS_H__
#define LITL_ENGINE_RENDER_COMPUTE_TEST_PASS_H__

#include "litl-engine/render/passes/computePass.hpp"

namespace litl
{
    /// <summary>
    /// A temporary test compute pass. To be removed before the release of v0.5.
    /// </summary>
    class ComputeTestPass : public ComputePass
    {
    public:

        ComputeTestPass() noexcept;

    protected:

        std::span<PassResourceUse const> declareResources(RenderView const& view) noexcept override;
        void recordView(CommandBufferHandle commandBuffer, RenderView const& view, RenderPassContext const& context) noexcept override;

    private:

        std::array<PassResourceUse, 1> m_uses{};
    };
}

#endif