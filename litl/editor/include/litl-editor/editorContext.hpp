#ifndef LITL_EDITOR_CONTEXT_H__
#define LITL_EDITOR_CONTEXT_H__

#include <string>
#include "litl-ecs/entity/entity.hpp"

namespace litl::editor
{
    struct EditorContext
    {
        float deltaTime{ 0.0f };
        Entity selectedEntity{ Entity::null() };
        std::string selectedEntityLabel{};
    };
}

#endif