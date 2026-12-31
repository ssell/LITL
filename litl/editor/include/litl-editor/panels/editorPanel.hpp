#ifndef LITL_EDITOR_PANEL_H__
#define LITL_EDITOR_PANEL_H__

#include "litl-editor/editorContext.hpp"
#include "litl-core/math/types.hpp"

namespace litl
{
    class ServiceProvider;
}

namespace litl::editor
{
    struct EditorPanelDescriptor
    {
        /// <summary>
        /// Shown in the tab, and identifies the panel in the saved layout. Must stay valid for as long as the panel exists.
        /// </summary>
        char const* name{ nullptr };

        // Only used the first time that the panel is shown, and only if it is not docked.
        vec2 position{ 10.0f, 30.0f };
        vec2 size{ 380.0f, 500.0f };

        /// <summary>
        /// The content covers the whole panel, such as an image. There is no padding or border around it, and no scrolling.
        /// </summary>
        bool isFilled{ false };
    };

    /// <summary>
    /// A window of the editor that can be docked. Handles what all panels have in common, so that they only have to draw their content.
    /// </summary>
    class EditorPanel
    {
    public:

        explicit EditorPanel(EditorPanelDescriptor const& descriptor) noexcept : m_descriptor(descriptor) {}

        virtual void setup(ServiceProvider& services) noexcept = 0;

        /// <summary>
        /// Call every frame, also while the panel is closed.
        /// </summary>
        void draw(EditorContext& context) noexcept;

        /// <summary>
        /// Adds a close button. The panel is only drawn while the flag is true, and the button sets it to false.
        /// </summary>
        void setCanClose(bool& closeFlag) noexcept { m_pCloseFlag = &closeFlag; }

        [[nodiscard]] char const* getName() const noexcept { return m_descriptor.name; }

        /// <summary>
        /// Is this the panel that was clicked or brought to the front last? Includes its popups. Always false while it can not be seen.
        /// Updated by draw. So in the frame that the focus moves to a panel that is drawn later, both panels can have it.
        /// </summary>
        [[nodiscard]] bool hasFocus() const noexcept { return m_hasFocus; }

    protected:

        /// <summary>
        /// Called between ImGui::Begin and End, and only while the panel can be seen.
        /// </summary>
        virtual void drawContent(EditorContext& context) noexcept = 0;

        /// <summary>
        /// Called instead of drawContent while the panel is closed, collapsed, or behind another tab.
        /// </summary>
        virtual void onHidden() noexcept {}

    private:

        EditorPanelDescriptor m_descriptor{};
        bool* m_pCloseFlag{ nullptr };          // Null if the panel can not be closed
        bool m_hasFocus{ false };
    };
}

#endif
