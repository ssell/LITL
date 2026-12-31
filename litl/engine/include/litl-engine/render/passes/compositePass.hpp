#ifndef LITL_ENGINE_RENDER_COMPOSITE_RENDER_PASS_H__
#define LITL_ENGINE_RENDER_COMPOSITE_RENDER_PASS_H__

#include <vector>

#include "litl-engine/assets/assetHandle.hpp"
#include "litl-engine/render/passes/renderPass.hpp"
#include "litl-renderer/resources/handles.hpp"
#include "litl-renderer/resources/shaderModuleTypes.hpp"
namespace litl
{
    class AssetManager;

    /// <summary>
    /// The final pass. Draws the render texture of each camera onto its output, with the post effects that are applied per pixel (bloom, tone mapping, vignette).
    /// </summary>
    class CompositePass : public RenderPass
    {
    public:

        void setup(ServiceProvider& services, RenderManager& renderManager, ObjectPool& objectPool) noexcept override;
        void process(RenderPassContext const& context) noexcept override;

    private:

        [[nodiscard]] bool beginOutputRender(RenderPassContext const& context, RenderOutput output) noexcept;
        void processOutput(RenderPassContext const& context, RenderOutput output) noexcept;
        [[nodiscard]] DataFormat getOutputFormat() const noexcept;
        [[nodiscard]] bool ensurePipelineExists() noexcept;

        AssetManager* m_pAssetManager{ nullptr };
        ShaderAssetHandle m_shaderAssetHandle{};
        GraphicsPipelineHandle m_graphicsPipelineHandle{};
    };
}

#endif