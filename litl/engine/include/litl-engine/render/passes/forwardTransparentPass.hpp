#ifndef LITL_ENGINE_RENDER_FORWARD_TRANSPARENT_RENDER_PASS_H__
#define LITL_ENGINE_RENDER_FORWARD_TRANSPARENT_RENDER_PASS_H__

#include "litl-engine/render/passes/renderPass.hpp"

namespace litl
{
    class ForwardTransparentPass : public RenderPass
    {
    public:

        void process(RenderPassContext const& context) noexcept override;

    private:

        void render(CommandBufferHandle commandBufferHandle, RenderView const& renderView, RenderPushConstants viewPushConstants) noexcept;
    };
}

#endif