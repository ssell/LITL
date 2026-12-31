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

        GpuTimingsPanel() noexcept : EditorPanel({ .name = "GPU Timings", .size = vec2{ 380.0f, 340.0f } }) {}

        void setup(ServiceProvider& services) noexcept override;

        /// <summary>
        /// Call once per frame, also while the panel is closed. It then has something to show as soon as it is opened.
        /// </summary>
        void update(GpuTimings const& timings, float dt) noexcept;

    private:

        void drawContent(EditorContext& context) noexcept override;

        static constexpr float IntervalSeconds = 0.5f;

        GpuTimingAverager m_averager{ IntervalSeconds };
    };
}

#endif
