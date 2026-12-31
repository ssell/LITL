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

    void GpuTimingsPanel::draw(EditorContext& context) noexcept
    {
        ImGui::SetNextWindowPos(ImVec2{ 10.0f, 30.0f }, ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2{ 380.0f, 340.0f }, ImGuiCond_FirstUseEver);

        // End is always called, also if Begin returns false because the panel is collapsed.
        if (ImGui::Begin(Name, m_pCloseFlag))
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

        ImGui::End();
    }
}
