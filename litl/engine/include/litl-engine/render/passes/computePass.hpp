#ifndef LITL_ENGINE_RENDER_COMPUTE_PASS_H__
#define LITL_ENGINE_RENDER_COMPUTE_PASS_H__

#include "litl-engine/render/passes/passBase.hpp"

namespace litl
{
    class ComputePass : public PassBase
    {
    public:

        void process(RenderPassContext const& context) noexcept override;
    };
}

#endif