#ifndef LITL_ENGINE_RENDER_COMPUTE_PASS_H__
#define LITL_ENGINE_RENDER_COMPUTE_PASS_H__

#include <string_view>

#include "litl-core/containers/common.hpp"
#include "litl-engine/render/passes/passBase.hpp"
#include "litl-engine/render/passes/passResourceUse.hpp"
#include "litl-engine/render/cameraTargets.hpp"
#include "litl-engine/assets/assetHandle.hpp"

namespace litl
{
    /// <summary>
    /// Base for passes that run a compute shader once per qualifying view.
    /// 
    /// The process() function owns the per-view loop of:
    /// 
    ///     * filter (via wantsView)
    ///     * barrier (via declareResources -> ResourceStateTracker)
    ///     * bind the pipeline
    ///     * hand off to recordView for bindings, push constants, and dispatches
    /// 
    /// Barriers between dispatches within a pass (for example, bloom's mip chain) are the derived pass's job.
    /// </summary>
    class ComputePass : public PassBase
    {
    public:

        void setup(ServiceProvider& services, RenderManager& renderManager, ObjectPool& objectPool) noexcept override;
        void destroy() noexcept override;
        void process(RenderPassContext const& context) noexcept override;

    protected:

        /// <summary>
        /// Both shaderPath and entryPoint must outlive the pass itself and should typically be string literals in practice.
        /// The camera features a view must have to be considered valid for the pass are provided in requiredFeatures.
        /// </summary>
        ComputePass(std::string_view shaderPath, std::string_view entryPoint, CameraFeatureFlag requiredFeatures) noexcept;

        /// <summary>
        /// Filter applied to views to determine if it is applicable to this compute pass.
        /// </summary>
        [[nodiscard]] virtual bool wantsView(RenderView const& view) const noexcept;

        /// <summary>
        /// 
        /// </summary>
        [[nodiscard]] virtual std::span<PassResourceUse const> declareResources(RenderView const& view) noexcept = 0;

        /// <summary>
        /// 
        /// </summary>
        virtual void recordView(CommandBufferHandle commandBuffer, RenderView const& view, RenderPassContext const& context) noexcept = 0;

        /// <summary>
        /// Dispatches enough groups to covers (width * height) using the shaders reflected [numthreads].
        /// The shader must still bounds-check the SV_DispatchThreadID.
        /// </summary>
        /// <param name="commandBuffer"></param>
        /// <param name="width"></param>
        /// <param name="height"></param>
        void dispatch2D(CommandBufferHandle commandBuffer, uint32_t width, uint32_t height) const noexcept;

        /// <summary>
        /// Retrieves the texture resource handle for the provided texture.
        /// </summary>
        [[nodiscard]] TextureResourceHandle resolveTextureResource(TextureHandle handle) const noexcept;

        template<typename T>
        void pushConstants(CommandBufferHandle commandBuffer, T const& data) const noexcept
        {
            static_assert(sizeof(T) <= constants::MaxPushConstantSize, "Compute pass push constants exceed the shared 128 byte range.");
            m_pRenderer->cmdPushConstants(commandBuffer, ShaderStage::All, generic_as_byte_span(&data, sizeof(T)));
        }

        Renderer const* m_pRenderer{ nullptr };
        ObjectPool* m_pObjectPool{ nullptr };

    private:

        /// <summary>
        /// Creates the compute pipeline if it does not yet exist.
        /// </summary>
        [[nodiscard]] bool ensurePipelineExists() noexcept;

        std::string_view m_shaderPath;
        std::string_view m_entryPoint;
        CameraFeatureFlag m_requiredFeatures{ CameraFeatureFlagBits::None };
        AssetManager* m_pAssetManager{ nullptr };
        ShaderAssetHandle m_shaderAssetHandle{};
        ComputePipelineHandle m_pipeline;
        uint32_t m_groupSizeX{ 0u };
        uint32_t m_groupSizeY{ 0u };
        std::vector<PipelineBarrierCommand> m_barrierScratch;
    };
}

#endif