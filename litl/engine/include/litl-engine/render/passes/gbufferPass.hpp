#ifndef LITL_ENGINE_RENDER_GBUFFER_PASS_H__
#define LITL_ENGINE_RENDER_GBUFFER_PASS_H__

#include "litl-engine/render/passes/renderPass.hpp"

namespace litl
{
    /// <summary>
    /// Writes the surfaces of all opaque and masked items to the G-buffer and scene depth, for views on the Deferred shading path.
    /// Items whose material does not support MaterialVariantType::GBuffer are skipped. ForwardOpaquePass draws them after the lighting.
    /// </summary>
    class GBufferPass : public RenderPass
    {
    public:

        void process(RenderPassContext const& context) noexcept override;

    protected:

        [[nodiscard]] GraphicsPipelineHandle resolveGraphicsPipelineHandle(Material* material) const noexcept override;
        [[nodiscard]] bool isValidRenderPassMaterial(Material const& material) const noexcept override;

    private:

        void render(RenderPassContext const& context, RenderView const& renderView) noexcept;
    };
}

#endif
