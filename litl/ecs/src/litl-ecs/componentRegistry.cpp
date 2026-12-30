#include <array>
#include <assert.h>
#include <mutex>
#include <optional>

#include "litl-core/assert.hpp"
#include "litl-core/containers/flatHashMap.hpp"
#include "litl-ecs/constants.hpp"
#include "litl-ecs/component/componentRegistry.hpp"
#include "litl-ecs/component/component.hpp"

namespace litl
{
    struct ComponentRegistryState
    {
        std::mutex mutex;
        std::array<ComponentDescriptor const*, ecs::constants::max_component_types> unstableIdLookup{};
        std::array<TypeId, ecs::constants::max_component_types> typeIds{};
        FlatHashMap<StableComponentTypeId, ComponentTypeId> stableIdLookup;
        ComponentTypeId nextId{ 1u };                // Never assign id 0 to let it indicate an uninitialized component type id.
    };

    namespace
    {
        static ComponentRegistryState& instance()
        {
            // Ensure a single registry that persists for the lifetime of the application.
            // Also thread-safe, lazy, and handles static initialization ordering issues.
            static ComponentRegistryState registry;
            return registry;
        }
    }

    ComponentDescriptor const* ComponentRegistry::findOrCreate(
        std::string_view name,
        TypeId typeId,
        size_t size,
        size_t alignment,
        ComponentBuildFunc build,
        ComponentMoveFunc move,
        ComponentDestroyFunc destroy,
        StructType const* structType) noexcept
    {
        const StableComponentTypeId stableId = ComponentDescriptor::getStableId(name);
        auto& registry = instance();

        std::lock_guard<std::mutex> lock(registry.mutex);

        if (const auto existingId = registry.stableIdLookup.find(stableId); existingId.has_value())
        {
            auto const* existing = registry.unstableIdLookup[*existingId];

            // The type differs if two components are registered with the same name.
            // The layout differs if two modules each have their own version of a component, such as one that was not rebuilt.
            if ((registry.typeIds[*existingId] != typeId) || (existing->size != size) || (existing->alignment != alignment))
            {
                logCritical("The component name '", name, "' is used by two different types.");
                LITL_FATAL_ASSERT_MSG(false, "Conflicting component registration.");
            }

            return existing;
        }

        const ComponentTypeId id = registry.nextId++;
        LITL_FATAL_ASSERT_MSG(id < ecs::constants::max_component_types, "Too many component types.");

        // Never deleted, as each module (executable or DLL) and the archetypes keep pointers to it.
        auto const* descriptor = new ComponentDescriptor(name, id, stableId, size, alignment, build, move, destroy, structType);

        registry.unstableIdLookup[id] = descriptor;
        registry.typeIds[id] = typeId;
        registry.stableIdLookup.insert(stableId, id);

        return descriptor;
    }

    ComponentDescriptor const* ComponentRegistry::find(ComponentTypeId id) noexcept
    {
        assert(id < ecs::constants::max_component_types);
        return instance().unstableIdLookup[id];
    }

    ComponentDescriptor const* ComponentRegistry::findByStableId(StableComponentTypeId stableId) noexcept
    {
        auto& registry = instance();

        // Components are registered on first use, which can be on any thread and move the entries of the map.
        std::lock_guard<std::mutex> lock(registry.mutex);

        auto find = registry.stableIdLookup.find(stableId);
        return (!find.has_value() ? nullptr : registry.unstableIdLookup[*find]);
    }
}