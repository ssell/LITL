#ifndef LITL_ENGINE_ECS_COMPONENTS_EDITOR_ONLY_H__
#define LITL_ENGINE_ECS_COMPONENTS_EDITOR_ONLY_H__

#include "litl-ecs/register.hpp"

namespace litl
{
    /// <summary>
    /// Marks an entity that belongs to the editor and not to the scene, such as the camera of the editor.
    /// It is neither listed by the editor nor saved with the scene.
    /// </summary>
    struct EditorOnly
    {

    };
}

LITL_REGISTER_COMPONENT(litl::EditorOnly);

#endif
