#include "editorUi.hpp"

#include <algorithm>

#include <imgui.h>

#include "litl-core/services/serviceProvider.hpp"
#include "litl-platform/window/window.hpp"

namespace litl::editor
{
    void EditorUi::setup(ServiceProvider& services, RenderManager& renderManager, ObjectPool& objectPool) noexcept
    {
        IMGUI_CHECKVERSION();

        m_pInput = services.get<Input>().get();
        m_pWindow = services.get<Window>().get();
        m_pImGuiContext = ImGui::CreateContext();

        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;           // Otherwise ImGui writes a file with the window positions to the working directory
        io.DisplaySize = ImVec2{ 1.0f, 1.0f };

        m_uiInput.setup(*m_pInput);
        m_uiRenderer.setup(services, renderManager, objectPool);

        m_lastFrameTime = std::chrono::steady_clock::now();
        m_pInput->setCaptureFunction([this](InputState const& input) { return buildFrame(input); });
    }

    void EditorUi::destroy() noexcept
    {
        m_pInput->removeCaptureFunction();
        m_uiRenderer.destroy();

        ImGui::DestroyContext(m_pImGuiContext);
        m_pImGuiContext = nullptr;
    }

    void EditorUi::process(RenderPassContext const& context) noexcept
    {
        m_uiRenderer.draw(context);
    }

    InputCapture EditorUi::buildFrame(InputState const& input) noexcept
    {
        ImGuiIO& io = ImGui::GetIO();

        const auto now = std::chrono::steady_clock::now();
        io.DeltaTime = (std::max)(std::chrono::duration<float>(now - m_lastFrameTime).count(), 0.0001f);       // ImGui does not allow 0
        m_lastFrameTime = now;

        // A minimized window has no size. ImGui would then move its windows, so keep the last size.
        if (!m_pWindow->isMinimized() && (m_pWindow->getFrameBufferWidth() > 0u) && (m_pWindow->getFrameBufferHeight() > 0u))
        {
            io.DisplaySize = ImVec2{ static_cast<float>(m_pWindow->getFrameBufferWidth()), static_cast<float>(m_pWindow->getFrameBufferHeight()) };
        }

        m_uiInput.addEvents(input);

        ImGui::NewFrame();
        ImGui::ShowDemoWindow();            // Todo (v0.6 step 2d): replace with the first panel.
        ImGui::Render();                    // Ends the frame. Does not draw anything yet.

        m_uiRenderer.updateTextures();

        return m_uiInput.finishFrame(input);
    }
}
