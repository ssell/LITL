#ifndef LITL_ENGINE_RENDER_LIGHT_CLUSTER_PASS_H__
#define LITL_ENGINE_RENDER_LIGHT_CLUSTER_PASS_H__

#include <span>

#include "litl-engine/objects/objectHandles.hpp"
#include "litl-engine/render/passes/computePass.hpp"

namespace litl
{
    /// <summary>
    /// Finds out which point lights reach which part of the view frustum, for every camera view that shades lights. See LightClusters.
    /// Runs before every pass that shades. Views without clusters loop over all of the lights instead, which gives the same image.
    /// </summary>
    class LightClusterPass : public ComputePass
    {
    public:

        LightClusterPass() noexcept;

        /// <summary>
        /// Sets RenderView::lightClustersAddr of each view that gets clusters this frame, and makes sure that the buffer has room for them.
        /// None do if there are no point lights, or while the shader is still loading.
        /// Must be called before the RenderPerPassData is written, as the address is part of it.
        /// </summary>
        void assignClusters(std::span<RenderView> views, uint32_t pointLightCount) noexcept;

        void process(RenderPassContext const& context) noexcept override;

    protected:

        [[nodiscard]] bool wantsView(RenderView const& view) const noexcept override;
        [[nodiscard]] std::span<PassResourceUse const> declareResources(RenderView const& view) noexcept override;
        void recordView(CommandBufferHandle commandBuffer, RenderView const& view, RenderPassContext const& context) noexcept override;

    private:

        /// <summary>
        /// Returns the address of a buffer that fits the clusters of the given number of views, or 0 on failure.
        /// </summary>
        [[nodiscard]] uint64_t acquireBuffer(uint32_t viewCount) noexcept;

        // Shared by all views, one after the other. A single copy is enough for all frames in flight, as the GPU both writes and reads it.
        GpuBufferHandle m_clusterBuffer{};
    };
}

#endif
