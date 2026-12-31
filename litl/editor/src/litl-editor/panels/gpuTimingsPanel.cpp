#include <imgui.h>

#include "litl-editor/panels/gpuTimingsPanel.hpp"

namespace litl::editor
{
    void GpuTimingsPanel::update(GpuTimings const& timings, float dt) noexcept
    {
        m_averager.update(timings, dt);
    }

    void GpuTimingsPanel::setup(ServiceProvider& services) noexcept
    {
        
    }

    void GpuTimingsPanel::drawContent(EditorContext& context) noexcept
    {
        const auto averages = m_averager.getAverages();

        ImGui::Text("%.0f frames per second", static_cast<double>(ImGui::GetIO().Framerate));

        if (averages.empty())
        {
            ImGui::TextWrapped("There are no timings. The GPU may not support them, or RendererConfiguration::maxGpuTimestampScopes is 0.");
        }
        else if (ImGui::BeginTable("Timings", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY))
        {
            ImGui::TableSetupScrollFreeze(0, 1);        // Keeps the header visible
            ImGui::TableSetupColumn("Pass", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("Average (ms)", ImGuiTableColumnFlags_WidthFixed);
            ImGui::TableSetupColumn("Highest (ms)", ImGuiTableColumnFlags_WidthFixed);
            ImGui::TableHeadersRow();

            for (const auto& scope : averages)
            {
                const float indent = static_cast<float>(scope.depth) * ImGui::GetStyle().IndentSpacing;

                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::SetCursorPosX(ImGui::GetCursorPosX() + indent);
                ImGui::TextUnformatted(scope.name.data(), scope.name.data() + scope.name.size());
                ImGui::TableNextColumn();
                ImGui::Text("%.3f", scope.averageMilliseconds);
                ImGui::TableNextColumn();
                ImGui::Text("%.3f", scope.highestMilliseconds);
            }

            ImGui::EndTable();
        }
    }
}
