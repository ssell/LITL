#ifndef LITL_ENGINE_RENDER_FORWARD_OPAQUE_RENDER_PASS_H__
#define LITL_ENGINE_RENDER_FORWARD_OPAQUE_RENDER_PASS_H__

#include "litl-engine/render/passes/renderPass.hpp"

namespace litl
{
    /// <summary>
    /// Responsible for rendering all opaque forward-rendered items.
    ///
    /// On the Forward shading path that is every opaque and masked item. On the Deferred path it is only those whose material does not support
    /// MaterialVariantType::GBuffer (e.g. unlit), which are drawn on top of the lit result and tested against the depth of the G-buffer pass.
    /// </summary>
    class ForwardOpaquePass : public RenderPass
    {
    public:

        void process(RenderPassContext const& context) noexcept override;

    protected:

        [[nodiscard]] bool isValidRenderPassMaterial(Material const& material) const noexcept override;

    private:

        void render(RenderPassContext const& context, RenderView const& renderView) noexcept;

        /// <summary>
        /// The shading path of the view that is being rendered.
        /// </summary>
        ShadingPath m_shadingPath{ ShadingPath::Forward };
    };
}

#endif
