#include <imgui.h>

#include "litl-editor/panels/editorPanel.hpp"

namespace litl::editor
{
    void EditorPanel::draw(EditorContext& context) noexcept
    {
        m_hasFocus = false;

        if ((m_pCloseFlag != nullptr) && !*m_pCloseFlag)
        {
            onHidden();
            return;
        }

        ImGui::SetNextWindowPos(ImVec2{ m_descriptor.position.x(), m_descriptor.position.y() }, ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2{ m_descriptor.size.x(), m_descriptor.size.y() }, ImGuiCond_FirstUseEver);

        ImGuiWindowFlags flags = ImGuiWindowFlags_None;

        if (m_descriptor.isFilled)
        {
            flags |= ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoCollapse;
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{ 0.0f, 0.0f });
            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);          // Would cover the edge of the content
        }

        const bool isVisible = ImGui::Begin(m_descriptor.name, m_pCloseFlag, flags);

        if (m_descriptor.isFilled)
        {
            ImGui::PopStyleVar(2);          // Before the content, as its popups and tooltips do have padding
        }

        if (isVisible)
        {
            drawContent(context);

            // After the content, as a click on it can give the panel the focus. A list that scrolls is a child window with a focus of its own.
            m_hasFocus = ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows);
        }
        else
        {
            onHidden();
        }

        ImGui::End();           // Always needed, also if Begin returns false
    }
}
