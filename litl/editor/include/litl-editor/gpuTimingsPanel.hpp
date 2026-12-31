#ifndef LITL_EDITOR_GPU_TIMINGS_PANEL_H__
#define LITL_EDITOR_GPU_TIMINGS_PANEL_H__

#include "litl-renderer/gpuTimingAverager.hpp"

namespace litl::editor
{
    /// <summary>
    /// Shows how long the GPU takes for each render pass.
    /// </summary>
    class GpuTimingsPanel final
    {
    public:

        static constexpr const char* Name = "GPU Timings";

        /// <summary>
        /// Call once per frame, also while the panel is closed. It then has something to show as soon as it is opened.
        /// </summary>
        void update(GpuTimings const& timings, float dt) noexcept;

        /// <param name="isOpen">Set to false if the user closes the panel.</param>
        void draw(bool& isOpen) const noexcept;

    private:

        static constexpr float IntervalSeconds = 0.5f;

        GpuTimingAverager m_averager{ IntervalSeconds };
    };
}

#endif
