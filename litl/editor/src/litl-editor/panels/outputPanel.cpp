#include <imgui.h>

#include "litl-editor/panels/outputPanel.hpp"
#include "litl-editor/uiRenderer.hpp"
#include "litl-core/services/serviceProvider.hpp"
#include "litl-engine/objects/objectPool.hpp"
#include "litl-engine/render/renderManager.hpp"
#include "litl-renderer/renderer.hpp"
#include "litl-platform/window/window.hpp"

namespace litl::editor
{
    namespace
    {
        // Resizing waits for the GPU and replaces every texture of the camera, which is too slow to do for each frame of a drag.
        constexpr float ResizeDelaySeconds = 0.15f;
    }

    void OutputPanel::setup(ServiceProvider& services) noexcept
    {
        auto window = services.get<Window>();

        m_pRenderManager = services.get<RenderManager>().get();
        m_pObjectPool = services.get<ObjectPool>().get();
        m_pRenderManager->setOutputSize(m_output, window->getFrameBufferWidth(), window->getFrameBufferHeight());
    }

    void OutputPanel::draw(EditorContext& context) noexcept
    {
        m_wasActive = m_isActive;
        m_isActive = false;
        m_isHovered = false;

        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{ 0.0f, 0.0f });
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);          // Would cover the edge of the image
        const bool isVisible = ImGui::Begin(m_pName, nullptr, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoCollapse);
        ImGui::PopStyleVar(2);

        const ImVec2 available = ImGui::GetContentRegionAvail();
        const RenderTexture* outputTexture = m_pObjectPool->getRenderTexture(m_pRenderManager->getOutputTextureHandle(m_output));
        const Texture* texture = (outputTexture != nullptr) ? m_pObjectPool->getTexture(outputTexture->getColorTextureHandle()) : nullptr;

        const bool isShown = isVisible && (texture != nullptr) && (available.x >= 1.0f) && (available.y >= 1.0f);

        // Takes effect this frame, as it is rendered after the UI is built. So a tab that comes to the front is never empty.
        m_pRenderManager->setOutputVisible(m_output, isShown);

        if (isShown)
        {
            const uint32_t width = static_cast<uint32_t>(available.x);
            const uint32_t height = static_cast<uint32_t>(available.y);

            updateOutputSize(width, height, context.deltaTime);

            const ImVec2 position = ImGui::GetCursorScreenPos();
            const ImVec2 size{ static_cast<float>(width), static_cast<float>(height) };
            const SwapChainDimensions outputSize = m_pRenderManager->getOutputSize(m_output);

            m_mouseArea = InputMouseArea{
                .offset = vec2{ position.x, position.y },
                .size = vec2{ size.x, size.y },
                .scale = vec2{ static_cast<float>(outputSize.width) / size.x, static_cast<float>(outputSize.height) / size.y }
            };

            ImGui::GetWindowDrawList()->AddImage(toImGuiTextureId(texture->getTextureTableIndex()), position, ImVec2{ position.x + size.x, position.y + size.y });

            // A button and not only the image, so that dragging on it neither moves the panel nor reaches the other panels.
            ImGui::InvisibleButton("Image", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
            m_isHovered = ImGui::IsItemHovered();
            m_isActive = ImGui::IsItemActive();
        }

        ImGui::End();
    }

    void OutputPanel::updateOutputSize(uint32_t width, uint32_t height, float dt) noexcept
    {
        const bool isFirst = (m_width == 0u);

        if ((width != m_width) || (height != m_height))
        {
            m_width = width;
            m_height = height;
            m_unchangedSeconds = 0.0f;
        }
        else
        {
            m_unchangedSeconds += dt;
        }

        // Until then the image is stretched. Does nothing if the output already has this size.
        if (isFirst || (m_unchangedSeconds >= ResizeDelaySeconds))
        {
            m_pRenderManager->setOutputSize(m_output, width, height);
        }
    }
}
