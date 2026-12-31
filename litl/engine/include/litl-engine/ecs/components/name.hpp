#ifndef LITL_ENGINE_ECS_COMPONENTS_NAME_H__
#define LITL_ENGINE_ECS_COMPONENTS_NAME_H__

#include "litl-core/shortText.hpp"
#include "litl-ecs/describeComponent.hpp"

namespace litl
{
    /// <summary>
    /// The name of an entity, for the editor and for logging. Optional, and does not have to be unique.
    /// 
    ///     commands.addComponent<Name>(entity, Name{ "Floor" });
    /// </summary>
    struct Name
    {
        ShortText value{};
    };
}

LITL_DESCRIBE_COMPONENT(litl::Name,
    LITL_FIELD(value));

#endif
