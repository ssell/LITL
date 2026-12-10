#ifndef LITL_ENGINE_RENDER_COMPUTE_PASS_H__
#define LITL_ENGINE_RENDER_COMPUTE_PASS_H__

#include "litl-engine/render/renderPass.hpp"

namespace litl
{
    class ComputePass : public RenderPass
    {
    public:

        void render(RenderPassContext const& context) noexcept override;
    };
}

#endif