#ifndef LITL_EDITOR_EDITOR_UI_H__
#define LITL_EDITOR_EDITOR_UI_H__

#include <chrono>
#include <string>

#include "litl-engine/render/passes/passBase.hpp"

#include "editorCamera.hpp"
#include "entityTreePanel.hpp"
#include "gpuTimingsPanel.hpp"
#include "inspectorPanel.hpp"
#include "scenePanel.hpp"
#include "uiInput.hpp"
#include "uiRenderer.hpp"

struct ImGuiContext;

namespace litl
{
    class Renderer;
    class Window;
    class World;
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

        /// <param name="layoutFile">Where to keep the arrangement of the panels between runs. UTF-8.</param>
        explicit EditorUi(std::string layoutFile) noexcept;

        void setup(ServiceProvider& services, RenderManager& renderManager, ObjectPool& objectPool) noexcept override;
        void destroy() noexcept override;
        void process(RenderPassContext const& context) noexcept override;

    private:

        /// <summary>
        /// Builds the UI of the frame, and returns which input it uses.
        /// </summary>
        [[nodiscard]] InputCapture buildFrame(InputState const& input) noexcept;

        void drawMenuBar() noexcept;

        /// <summary>
        /// Lets panels be attached to the sides of the window and to each other, and arranges them if there is no saved layout.
        /// </summary>
        void updateLayout() noexcept;

        /// <summary>
        /// Starts or pauses the game, from the next frame on. Pausing does not undo what the game has changed.
        /// </summary>
        void setGameRunning(bool isRunning) noexcept;

        ImGuiContext* m_pImGuiContext{ nullptr };
        Input* m_pInput{ nullptr };
        Window* m_pWindow{ nullptr };
        Renderer const* m_pRenderer{ nullptr };
        World* m_pWorld{ nullptr };
        UiInput m_uiInput{};
        UiRenderer m_uiRenderer{};
        EditorCamera m_editorCamera{};
        ScenePanel m_scenePanel{};
        EntityTreePanel m_entityTreePanel{};
        InspectorPanel m_inspectorPanel{};
        GpuTimingsPanel m_gpuTimingsPanel{};
        Entity m_selectedEntity{ Entity::null() };
        std::string m_layoutFile;               // ImGui expects a pointer that stays valid
        bool m_resetLayout{ false };
        bool m_isGameRunning{ false };
        bool m_showEntities{ true };
        bool m_showInspector{ true };
        bool m_showGpuTimings{ true };
        bool m_showImGuiDemo{ false };
        std::chrono::steady_clock::time_point m_lastFrameTime{};
    };
}

#endif
