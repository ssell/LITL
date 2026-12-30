#ifndef LITL_ENGINE_ECS_COMPONENT_REGISTRY_H__
#define LITL_ENGINE_ECS_COMPONENT_REGISTRY_H__

#include "litl-ecs/constants.hpp"
#include "litl-ecs/component/component.hpp"

namespace litl
{
    /// <summary>
    /// Used for maintaining mappings of stable id <-> descriptor and runtime (not templated) component resolution.
    /// </summary>
    class ComponentRegistry
    {
    public:

        /// <summary>
        /// Returns the descriptor registered with the name, and creates it if there is none yet.
        /// It is a fatal error if the name is already used by a different component type.
        /// </summary>
        static ComponentDescriptor const* findOrCreate(
            std::string_view name,
            TypeId typeId,
            size_t size,
            size_t alignment,
            ComponentBuildFunc build,
            ComponentMoveFunc move,
            ComponentDestroyFunc destroy,
            StructType const* structType) noexcept;

        static ComponentDescriptor const* find(ComponentTypeId unstableId) noexcept;
        static ComponentDescriptor const* findByStableId(StableComponentTypeId stableId) noexcept;

    protected:

    private:

    };
}

#endif