#ifndef LITL_ENGINE_RENDER_RENDER_OUTPUT_H__
#define LITL_ENGINE_RENDER_RENDER_OUTPUT_H__

#include <cstdint>

namespace litl
{
    /// <summary>
    /// A finished image, which the cameras that belong to it are combined into. Each one has its own size.
    /// See CameraDescriptor::output and RenderManager::setOutputSize.
    /// </summary>
    enum class RenderOutput : uint32_t
    {
        /// <summary>
        /// What the player sees: the window, or a panel of the editor.
        /// </summary>
        Game = 0u,

        /// <summary>
        /// The view that a scene is edited in. Does not exist outside of the editor.
        /// </summary>
        Editor = 1u,

        Count
    };
}

#endif
