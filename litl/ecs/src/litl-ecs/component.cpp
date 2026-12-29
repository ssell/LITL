#include <string_view>
#include "litl-core/hash.hpp"
#include "litl-ecs/component/component.hpp"
#include "litl-ecs/component/componentRegistry.hpp"

namespace litl
{
    ComponentDescriptor const* ComponentDescriptor::findOrCreate(
        std::string_view name,
        TypeId typeId,
        size_t size,
        size_t alignment,
        ComponentBuildFunc build,
        ComponentMoveFunc move,
        ComponentDestroyFunc destroy) noexcept
    {
        return ComponentRegistry::findOrCreate(name, typeId, size, alignment, build, move, destroy);
    }

    StableComponentTypeId ComponentDescriptor::getStableId(std::string_view componentName) noexcept
    {
        return hashString(componentName);
    }

    ComponentDescriptor const* ComponentDescriptor::get(ComponentTypeId componentTypeId) noexcept
    {
        return ComponentRegistry::find(componentTypeId);
    }
}