#ifndef LITL_ENGINE_RENDER_TAA_PASS_H__
#define LITL_ENGINE_RENDER_TAA_PASS_H__

#include <array>

#include "litl-engine/render/passes/computePass.hpp"

namespace litl
{
    /// <summary>
    /// Temporal anti-aliasing for camera views with the Taa feature. Blends the jittered scene color with the result of the previous frame,
    /// which is looked up at where each surface was back then. Runs after everything that writes scene color, and before bloom.
    /// The result goes into the current history buffer, which is also what the passes after it read (RenderView::finalColor).
    /// 
    /// Follows the camera, and on the Deferred shading path also the movement of objects. Those that are not in the G-buffer
    /// (transparent, unlit, or shaded forward) may leave a trail.
    /// </summary>
    class TaaPass : public ComputePass
    {
    public:

        TaaPass() noexcept;

        void setup(ServiceProvider& services, RenderManager& renderManager, ObjectPool& objectPool) noexcept override;

        /// <summary>
        /// Returns true if the view is resolved by TAA this frame. It needs the Taa feature, a render texture with color and depth, and the
        /// TAA shader to have finished loading. Views that show a debug view never are. The RenderManager uses this to set RenderView::hasTaa.
        /// </summary>
        [[nodiscard]] bool supportsView(RenderView const& view) noexcept;

    protected:

        [[nodiscard]] bool wantsView(RenderView const& view) const noexcept override;
        [[nodiscard]] std::span<PassResourceUse const> declareResources(RenderView const& view) noexcept override;
        void recordView(CommandBufferHandle commandBuffer, RenderView const& view, RenderPassContext const& context) noexcept override;

    private:

        static constexpr std::size_t SceneColorIndex = 0u;
        static constexpr std::size_t DepthIndex = 1u;
        static constexpr std::size_t HistoryIndex = 2u;
        static constexpr std::size_t OutputIndex = 3u;
        static constexpr std::size_t VelocityIndex = 4u;        // Only if the view is deferred

        RenderManager* m_pRenderManager{ nullptr };
        std::array<PassResourceUse, VelocityIndex + 1u> m_uses{};
    };
}

#endif
