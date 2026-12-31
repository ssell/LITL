#ifndef LITL_EDITOR_OUTPUT_PANEL_H__
#define LITL_EDITOR_OUTPUT_PANEL_H__

#include <cstdint>

#include "litl-editor/panels/editorPanel.hpp"
#include "litl-core/math/types.hpp"
#include "litl-engine/render/renderOutput.hpp"
#include "litl-platform/input/inputCapture.hpp"

namespace litl
{
    class ObjectPool;
    class RenderManager;
}

namespace litl::editor
{
    /// <summary>
    /// Shows the finished image of a RenderOutput, which is rendered in the size of this panel. Nothing is rendered while the panel can not be seen.
    /// </summary>
    class OutputPanel final : public EditorPanel
    {
    public:

        /// <param name="name">Must stay valid for as long as the panel exists.</param>
        OutputPanel(char const* name, RenderOutput output) noexcept : EditorPanel({ .name = name, .isFilled = true }), m_output(output) {}

        void setup(ServiceProvider& services) noexcept override;

        /// <summary>
        /// Is the mouse over the image with nothing on top, or was a button pressed there and is still held?
        /// </summary>
        [[nodiscard]] bool hasMouse() const noexcept { return m_isHovered || m_isActive; }

        /// <summary>
        /// Is a mouse button held that was pressed on the image? Includes the frame in which it is released.
        /// </summary>
        [[nodiscard]] bool isActive() const noexcept { return m_isActive || m_wasActive; }

        /// <summary>
        /// Does the panel have the focus, and an image to go with it?
        /// </summary>
        [[nodiscard]] bool hasKeyboard() const noexcept { return hasFocus() && m_isImageShown; }

        /// <summary>
        /// Where the image is within the window.
        /// </summary>
        [[nodiscard]] InputMouseArea const& getMouseArea() const noexcept { return m_mouseArea; }

    private:

        void drawContent(EditorContext& context) noexcept override;
        void onHidden() noexcept override;

        /// <summary>
        /// Also forgets what the mouse did on the image, for drawContent to find out again.
        /// </summary>
        void setImageShown(bool isShown) noexcept;
        void updateOutputSize(uint32_t width, uint32_t height, float dt) noexcept;

        RenderOutput m_output{};
        RenderManager* m_pRenderManager{ nullptr };
        ObjectPool* m_pObjectPool{ nullptr };
        InputMouseArea m_mouseArea{};
        uint32_t m_width{ 0u };             // Of the panel. The output follows once this no longer changes.
        uint32_t m_height{ 0u };
        float m_unchangedSeconds{ 0.0f };
        bool m_isImageShown{ false };
        bool m_isHovered{ false };
        bool m_isActive{ false };
        bool m_wasActive{ false };
    };
}

#endif
