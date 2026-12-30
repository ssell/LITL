#ifndef LITL_ENGINE_ECS_COMPONENT_H__
#define LITL_ENGINE_ECS_COMPONENT_H__

#include <functional>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "litl-core/api.hpp"
#include "litl-core/reflection/field.hpp"
#include "litl-core/types.hpp"
#include "litl-ecs/constants.hpp"
#include "litl-ecs/register.hpp"

namespace litl
{
    using ComponentBuildFunc   = void (*)(void* destination);
    using ComponentMoveFunc    = void (*)(void* from, void* to);
    using ComponentDestroyFunc = void (*)(void* ptr);

    /// <summary>
    /// Components are stored in raw byte buffers.
    /// These descriptors define the shape and how to interact with them.
    /// </summary>
    struct ComponentDescriptor
    {
        ComponentDescriptor(
            std::string_view name, 
            ComponentTypeId id, 
            StableComponentTypeId stableId, 
            size_t size, 
            size_t alignment,
            ComponentBuildFunc build,
            ComponentMoveFunc move,
            ComponentDestroyFunc destroy,
            StructType const* structType)
            : name(name), id(id), stableId(stableId), size(size), alignment(alignment), build(build), move(move), destroy(destroy), structType(structType)
        {

        }

        /// <summary>
        /// The name that the component was registered with, such as "litl::Transform".
        /// Like the functions below, this points into the module (executable or DLL) that was the first to use the component. Modules are never unloaded.
        /// </summary>
        const std::string_view name;

        /// <summary>
        /// Component ID that is stable/guaranteed for the current application run only. Use for indexing, etc.
        /// </summary>
        const ComponentTypeId id;

        /// <summary>
        /// Component ID that is stable/guaranteed across application runs. Use for networking, serialization, etc.
        /// </summary>
        const StableComponentTypeId stableId;

        const size_t size;
        const size_t alignment;

        const ComponentBuildFunc build;
        const ComponentMoveFunc move;
        const ComponentDestroyFunc destroy;

        /// <summary>
        /// The fields of the component. Null if it has no LITL_DESCRIBE, such as those that are only used internally.
        /// </summary>
        StructType const* const structType;

        template<ValidComponentType T>
        static ComponentDescriptor const* get() noexcept
        {
            // The descriptor itself is owned by the engine, so that there is only one per component type. The static is a cache,
            // as each module (executable or DLL) has its own copy of it. The descriptor exists for the lifetime of the application.
            static ComponentDescriptor const* const descriptor = findOrCreate(
                type_name<T>(),
                type_id<T>(),
                sizeof(T),
                alignof(T),
                [](void* to) { new (to) T(); },                                                     // allocate into the pre-existing buffer location being pointed to
                [](void* from, void* to) { new (to) T(std::move(*reinterpret_cast<T*>(from))); },   // move into the other specified location
                [](void* ptr) { reinterpret_cast<T*>(ptr)->~T(); },                                 // invoke the destructor for T 
                ComponentRegistration<T>::structType);

            return descriptor;
        }

        LITL_API static ComponentDescriptor const* get(ComponentTypeId componentTypeId) noexcept;

        /// <summary>
        /// Returns the component that was registered with the name, or null if there is none.
        /// Components are registered on first use, or by registerComponents.
        /// </summary>
        [[nodiscard]] LITL_API static ComponentDescriptor const* find(std::string_view componentName) noexcept;

        template<ValidComponentType T>
        static StableComponentTypeId getStableId() noexcept
        {
            return getStableId(type_name<T>());
        }

        LITL_API static StableComponentTypeId getStableId(std::string_view componentName) noexcept;

    private:

        LITL_API static ComponentDescriptor const* findOrCreate(
            std::string_view name,
            TypeId typeId,
            size_t size,
            size_t alignment,
            ComponentBuildFunc build,
            ComponentMoveFunc move,
            ComponentDestroyFunc destroy,
            StructType const* structType) noexcept;
    };

    /// <summary>
    /// Makes the components known to the engine, so that they can be found by name before anything has used them.
    /// </summary>
    template<ValidComponentType... ComponentTypes>
    void registerComponents() noexcept
    {
        (ComponentDescriptor::get<ComponentTypes>(), ...);
    }

    template<ValidComponentType ComponentType>
    ComponentTypeId getComponentTypeId() noexcept
    {
        return ComponentDescriptor::get<ComponentType>()->id;
    }

    template<ValidComponentType ComponentType>
    StableComponentTypeId getStableComponentTypeId() noexcept
    {
        return ComponentDescriptor::get<ComponentType>()->stableId;
    }

    template<ValidComponentType ComponentType>
    void foldComponentTypesIntoVector(std::vector<ComponentTypeId>& componentTypeIds) noexcept
    {
        componentTypeIds.emplace_back(ComponentDescriptor::get<ComponentType>()->id);
    }
}

#endif