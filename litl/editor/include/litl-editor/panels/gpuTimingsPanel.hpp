#ifndef LITL_EDITOR_GPU_TIMINGS_PANEL_H__
#define LITL_EDITOR_GPU_TIMINGS_PANEL_H__

#include "litl-editor/panels/editorPanel.hpp"
#include "litl-renderer/gpuTimingAverager.hpp"

namespace litl::editor
{
    /// <summary>
    /// Shows how long the GPU takes for each render pass.
    /// </summary>
    class GpuTimingsPanel final : public EditorPanel
    {
    public:

        static constexpr const char* Name = "GPU Timings";

        void setup(ServiceProvider& services) noexcept override;
        void draw(EditorContext& context) noexcept override;

        /// <summary>
        /// Call once per frame, also while the panel is closed. It then has something to show as soon as it is opened.
        /// </summary>
        void update(GpuTimings const& timings, float dt) noexcept;

    private:

        static constexpr float IntervalSeconds = 0.5f;

        GpuTimingAverager m_averager{ IntervalSeconds };
    };
}

#endif
