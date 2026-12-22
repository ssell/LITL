#ifndef LITL_ENGINE_RENDER_DEPTH_ONLY_PASS_H__
#define LITL_ENGINE_RENDER_DEPTH_ONLY_PASS_H__

#include "litl-engine/render/passes/renderPass.hpp"

namespace litl
{
    class DepthOnlyPass : public RenderPass
    {
    public:

        void process(RenderPassContext const& context) noexcept override;

    protected:

        [[nodiscard]] GraphicsPipelineHandle resolveGraphicsPipelineHandle(Material* material) const noexcept override;

    private:

        void render(RenderPassContext const& context, RenderView const& renderView) noexcept;
    };
}

#endif