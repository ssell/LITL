#include <algorithm>
#include <utility>
#include <imgui.h>
#include <imgui_internal.h>         // For DockBuilder, which has no public version

#include "litl-editor/editorUi.hpp"
#include "litl-core/services/serviceProvider.hpp"
#include "litl-ecs/world.hpp"
#include "litl-engine/render/renderManager.hpp"
#include "litl-platform/window/window.hpp"
#include "litl-renderer/renderer.hpp"

namespace litl::editor
{
    EditorUi::EditorUi(std::string layoutFile) noexcept
        : m_layoutFile(std::move(layoutFile))
    {

    }

    void EditorUi::setup(ServiceProvider& services, RenderManager& renderManager, ObjectPool& objectPool) noexcept
    {
        IMGUI_CHECKVERSION();

        m_pInput = services.get<Input>().get();
        m_pWindow = services.get<Window>().get();
        m_pRenderer = renderManager.getRenderer();
        m_pWorld = services.get<World>().get();
        m_pImGuiContext = ImGui::CreateContext();

        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = m_layoutFile.c_str();          // Read before the first frame, and written after changes
        io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
        io.DisplaySize = ImVec2{ 1.0f, 1.0f };

        m_uiInput.setup(*m_pInput);
        m_uiRenderer.setup(services, renderManager, objectPool);
        m_gamePanel.setup(renderManager, objectPool, m_pWindow->getFrameBufferWidth(), m_pWindow->getFrameBufferHeight());         // First, see RenderManager::setOutputSize
        m_scenePanel.setup(renderManager, objectPool, m_pWindow->getFrameBufferWidth(), m_pWindow->getFrameBufferHeight());
        m_entityTreePanel.setup(services, objectPool);
        m_inspectorPanel.setup(services);
        m_editorCamera.setup(services, renderManager, objectPool);
        setGameRunning(false);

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
        updateGameCursor(input);
        m_gpuTimingsPanel.update(m_pRenderer->getGpuTimings(), io.DeltaTime);

        const bool wasFlying = m_editorCamera.isFlying();

        // Not an ImGui shortcut, as those do not work while the game has the keyboard. It is also the only way back if the game locks the cursor.
        if (input.keyboard.pressed[static_cast<uint32_t>(Key::F5)])
        {
            setGameRunning(!m_isGameRunning);
        }

        ImGui::NewFrame();

        if (!m_panelsToFocus.empty())
        {
            // Only one per frame, as ImGui selects the tab of the window that has the focus at the end of it.
            ImGui::SetWindowFocus(m_panelsToFocus.front());
            m_panelsToFocus.erase(m_panelsToFocus.begin());
        }

        drawMenuBar();
        updateLayout();

        m_scenePanel.draw(io.DeltaTime);
        m_gamePanel.draw(io.DeltaTime);

        // Also if its index is already used by a new entity, as that one has another version.
        if (!m_pWorld->isAlive(m_selectedEntity))
        {
            m_selectedEntity = Entity::null();
        }

        if (m_showEntities)
        {
            m_entityTreePanel.draw(m_showEntities, m_selectedEntity);
        }

        if (m_showGpuTimings)
        {
            m_gpuTimingsPanel.draw(m_showGpuTimings);
        }

        if (m_showInspector)
        {
            m_inspectorPanel.draw(m_showInspector, m_selectedEntity, m_selectedEntity.isNull() ? std::string{} : m_entityTreePanel.getLabel(m_selectedEntity));
        }

        if (m_showImGuiDemo)
        {
            ImGui::ShowDemoWindow(&m_showImGuiDemo);
        }

        m_editorCamera.update(input, m_scenePanel.hasMouse(), io.DeltaTime);

        if (m_editorCamera.isFlying() && !wasFlying)
        {
            ImGui::SetWindowFocus(nullptr);         // Otherwise WASD would also be typed into the text box that was used last
        }

        ImGui::Render();                    // Ends the frame. Does not draw anything yet.

        m_uiRenderer.updateTextures();

        InputCapture capture = m_uiInput.finishFrame(input, m_gamePanel);

        // The game does not get any input while it is paused. This includes the last frame before that, so that it still sees the release
        // of every key that is held. When it continues, a key that is still held is ignored until it is pressed again.
        // The same goes for a running game while the editor's camera is used, up to and including the frame in which that ends.
        if (m_pWorld->isEditMode() || !m_isGameRunning || wasFlying || m_editorCamera.isFlying())
        {
            capture.mouse = true;
            capture.keyboard = true;
        }

        return capture;
    }

    void EditorUi::setGameRunning(bool isRunning) noexcept
    {
        m_isGameRunning = isRunning;
        m_pWorld->setEditMode(!isRunning);
        m_editorCamera.stopFlying();            // The cursor is about to change hands

        if (isRunning)
        {
            m_panelsToFocus.push_back(m_gamePanel.getName());
        }
    }

    void EditorUi::updateGameCursor(InputState const& input) noexcept
    {
        // The game sets its cursor while it starts, which is not part of the input until the second frame.
        if ((m_pWorld->getFrame() < 2u) || (m_pWorld->isEditMode() == m_isGameCursorPaused))
        {
            return;
        }

        m_isGameCursorPaused = m_pWorld->isEditMode();

        if (m_isGameCursorPaused)
        {
            m_gameCursorMode = input.mouse.mode;
        }

        m_pInput->setCursorMode(m_isGameCursorPaused ? CursorMode::Normal : m_gameCursorMode);
    }

    void EditorUi::updateLayout() noexcept
    {
        const ImGuiID dockSpaceId = ImHashStr("LITL_EDITOR_DockSpace");
        const ImGuiViewport* viewport = ImGui::GetMainViewport();

        if (m_resetLayout || (ImGui::DockBuilderGetNode(dockSpaceId) == nullptr))
        {
            constexpr float leftWidth = 240.0f;
            constexpr float rightWidth = 380.0f;

            m_resetLayout = false;

            ImGui::DockBuilderRemoveNode(dockSpaceId);
            ImGui::DockBuilderAddNode(dockSpaceId, ImGuiDockNodeFlags_DockSpace);
            ImGui::DockBuilderSetNodeSize(dockSpaceId, viewport->WorkSize);

            // Each split takes a part of what is left. The scene and the game get the rest.
            const auto toRatio = [](float width, float available) { return std::clamp(width / (std::max)(available, 1.0f), 0.1f, 0.4f); };
            ImGuiID sceneNode{ 0u };
            const ImGuiID rightNode = ImGui::DockBuilderSplitNode(dockSpaceId, ImGuiDir_Right, toRatio(rightWidth, viewport->WorkSize.x), nullptr, &sceneNode);
            const ImGuiID leftNode = ImGui::DockBuilderSplitNode(sceneNode, ImGuiDir_Left, toRatio(leftWidth, viewport->WorkSize.x - rightWidth), nullptr, &sceneNode);

            ImGui::DockBuilderDockWindow(m_scenePanel.getName(), sceneNode);
            ImGui::DockBuilderDockWindow(m_gamePanel.getName(), sceneNode);         // A second tab
            ImGui::DockBuilderDockWindow(EntityTreePanel::Name, leftNode);
            ImGui::DockBuilderDockWindow(InspectorPanel::Name, rightNode);
            ImGui::DockBuilderDockWindow(GpuTimingsPanel::Name, rightNode);        // A second tab
            ImGui::DockBuilderFinish(dockSpaceId);

            m_panelsToFocus = { InspectorPanel::Name, m_scenePanel.getName() };
        }
        else if (ImGui::FindWindowSettingsByID(ImHashStr(m_gamePanel.getName())) == nullptr)
        {
            // The layout was saved before there was a panel for the game.
            if (const ImGuiWindowSettings* scene = ImGui::FindWindowSettingsByID(ImHashStr(m_scenePanel.getName())); (scene != nullptr) && (scene->DockId != 0u))
            {
                ImGui::DockBuilderDockWindow(m_gamePanel.getName(), scene->DockId);
            }
        }

        ImGui::DockSpaceOverViewport(dockSpaceId, viewport);
    }

    void EditorUi::drawMenuBar() noexcept
    {
        if (!ImGui::BeginMainMenuBar())
        {
            return;
        }

        if (ImGui::BeginMenu("Game"))
        {
            if (ImGui::MenuItem("Run Game", "F5", m_isGameRunning))
            {
                setGameRunning(!m_isGameRunning);
            }

            ImGui::SetItemTooltip("Stopping the game does not undo what it has changed.");
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("View"))
        {
            ImGui::MenuItem(EntityTreePanel::Name, nullptr, &m_showEntities);
            ImGui::MenuItem(InspectorPanel::Name, nullptr, &m_showInspector);
            ImGui::MenuItem(GpuTimingsPanel::Name, nullptr, &m_showGpuTimings);
            ImGui::Separator();
            ImGui::MenuItem("ImGui Demo", nullptr, &m_showImGuiDemo);
            ImGui::Separator();

            if (ImGui::MenuItem("Reset Layout"))
            {
                m_showEntities = true;
                m_showInspector = true;
                m_showGpuTimings = true;
                m_resetLayout = true;
            }

            ImGui::EndMenu();
        }

        ImGui::EndMainMenuBar();
    }
}
