#ifndef LITL_EDITOR_EDITOR_UI_H__
#define LITL_EDITOR_EDITOR_UI_H__

#include <chrono>

#include "litl-engine/render/passes/passBase.hpp"

#include "gpuTimingsPanel.hpp"
#include "uiInput.hpp"
#include "uiRenderer.hpp"

struct ImGuiContext;

namespace litl
{
    class Renderer;
    class Window;
}

namespace litl::editor
{
    /// <summary>
    /// The UI of the editor. It is the overlay pass of the engine, and so is set up, drawn, and destroyed by the RenderManager.
    ///
    /// The UI is built at the start of the frame, when the engine asks which input the UI uses (Input::setCaptureFunction).
    /// At that point no systems are running. It is drawn at the end of the frame, if the frame is rendered at all.
    /// </summary>
    class EditorUi final : public PassBase
    {
    public:

        void setup(ServiceProvider& services, RenderManager& renderManager, ObjectPool& objectPool) noexcept override;
        void destroy() noexcept override;
        void process(RenderPassContext const& context) noexcept override;

    private:

        /// <summary>
        /// Builds the UI of the frame, and returns which input it uses.
        /// </summary>
        [[nodiscard]] InputCapture buildFrame(InputState const& input) noexcept;

        void drawMenuBar() noexcept;

        ImGuiContext* m_pImGuiContext{ nullptr };
        Input* m_pInput{ nullptr };
        Window* m_pWindow{ nullptr };
        Renderer const* m_pRenderer{ nullptr };
        UiInput m_uiInput{};
        UiRenderer m_uiRenderer{};
        GpuTimingsPanel m_gpuTimingsPanel{};
        bool m_showGpuTimings{ true };
        bool m_showImGuiDemo{ false };
        std::chrono::steady_clock::time_point m_lastFrameTime{};
    };
}

#endif
