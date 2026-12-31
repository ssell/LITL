#ifndef LITL_EDITOR_SCENE_PANEL_H__
#define LITL_EDITOR_SCENE_PANEL_H__

#include <cstdint>

#include "litl-core/math/types.hpp"
#include "litl-platform/input/inputCapture.hpp"

namespace litl
{
    class ObjectPool;
    class RenderManager;
}

namespace litl::editor
{
    /// <summary>
    /// Shows the finished image of the scene. The scene is rendered in the size of this panel.
    /// </summary>
    class ScenePanel final
    {
    public:

        static constexpr char const* Name = "Scene";

        /// <param name="width">The size until the panel is first drawn.</param>
        void setup(RenderManager& renderManager, ObjectPool& objectPool, uint32_t width, uint32_t height) noexcept;

        void draw(float dt) noexcept;

        /// <summary>
        /// Is the mouse over the image with nothing on top, or was a button pressed there and is still held?
        /// </summary>
        [[nodiscard]] bool hasMouse() const noexcept { return m_isHovered || m_isActive; }

        /// <summary>
        /// Is a mouse button held that was pressed on the image? Includes the frame in which it is released.
        /// </summary>
        [[nodiscard]] bool isActive() const noexcept { return m_isActive || m_wasActive; }

        /// <summary>
        /// Where the image is within the window.
        /// </summary>
        [[nodiscard]] InputMouseArea const& getMouseArea() const noexcept { return m_mouseArea; }

    private:

        void updateSceneSize(uint32_t width, uint32_t height, float dt) noexcept;

        RenderManager* m_pRenderManager{ nullptr };
        ObjectPool* m_pObjectPool{ nullptr };
        InputMouseArea m_mouseArea{};
        uint32_t m_width{ 0u };             // Of the panel. The scene follows once this no longer changes.
        uint32_t m_height{ 0u };
        float m_unchangedSeconds{ 0.0f };
        bool m_isHovered{ false };
        bool m_isActive{ false };
        bool m_wasActive{ false };
    };
}

#endif
