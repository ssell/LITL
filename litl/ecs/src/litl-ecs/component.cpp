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
        ComponentDestroyFunc destroy,
        StructType const* structType) noexcept
    {
        return ComponentRegistry::findOrCreate(name, typeId, size, alignment, build, move, destroy, structType);
    }

    StableComponentTypeId ComponentDescriptor::getStableId(std::string_view componentName) noexcept
    {
        return hashString(componentName);
    }

    ComponentDescriptor const* ComponentDescriptor::get(ComponentTypeId componentTypeId) noexcept
    {
        return ComponentRegistry::find(componentTypeId);
    }

    ComponentDescriptor const* ComponentDescriptor::find(std::string_view componentName) noexcept
    {
        auto const* descriptor = ComponentRegistry::findByStableId(getStableId(componentName));

        // The id is a hash of the name. An unknown name, such as from a file, could have the same one.
        return ((descriptor != nullptr) && (descriptor->name == componentName)) ? descriptor : nullptr;
    }
}