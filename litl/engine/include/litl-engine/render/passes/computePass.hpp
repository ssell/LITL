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
    /// Barriers between dispatches within a pass (for example, bloom's mip chain) are the derived pass's job, see issueBarriers.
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
        /// Issues the barriers needed for the given uses. Already done by process() for what declareResources returns.
        /// Call this from recordView, ahead of each following dispatch that uses a texture or mip differently than the one before it.
        /// </summary>
        void issueBarriers(RenderPassContext const& context, std::span<PassResourceUse const> uses) noexcept;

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

        /// <summary>
        /// Pushes the constants for the bound compute pipeline. Returns false (and logs) on failure.
        /// </summary>
        template<typename T>
        bool pushConstants(CommandBufferHandle commandBuffer, T const& data) const noexcept
        {
            static_assert(sizeof(T) <= constants::MaxPushConstantSize, "Compute pass push constants exceed the shared 128 byte range.");
            return pushConstantBytes(commandBuffer, generic_as_byte_span(&data, sizeof(T)));
        }

        /// <summary>
        /// Binds a texture to the bound compute pipeline under the name it is declared with in the shader.
        /// Returns false (and logs) on failure, for example when the name doesn't match the shader declaration.
        /// </summary>
        bool bindTexture(CommandBufferHandle commandBuffer, TextureResourceHandle texture, StringId shaderName, TextureBindingView view) const noexcept;

        /// <summary>
        /// Creates the compute pipeline if it does not yet exist. Returns false while the shader is still loading, or if it failed to.
        /// </summary>
        [[nodiscard]] bool ensurePipelineExists() noexcept;

        Renderer const* m_pRenderer{ nullptr };
        ObjectPool* m_pObjectPool{ nullptr };

    private:

        bool pushConstantBytes(CommandBufferHandle commandBuffer, std::span<std::byte const> data) const noexcept;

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