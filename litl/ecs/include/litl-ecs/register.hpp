#ifndef LITL_ECS_REGISTER_H__
#define LITL_ECS_REGISTER_H__

#include "litl-core/reflection/field.hpp"
#include "litl-core/types.hpp"
#include "litl-ecs/constants.hpp"

namespace litl
{
    /// <summary>
    /// What is known about a component where it is registered. Left undefined, so that using a component without LITL_REGISTER_COMPONENT is a compile-time error.
    /// 
    /// This is why the description is looked up here, and not where the component is used: not every file that uses a component has to include its description,
    /// and the linker would then silently pick one of the different versions.
    /// </summary>
    template<typename T>
    struct ComponentRegistration;

    /// <summary>
    /// Returns the described fields of the type, or null if it has no description.
    /// </summary>
    template<typename T>
    [[nodiscard]] consteval StructType const* getStructType() noexcept
    {
        if constexpr (Described<T>)
        {
            return &StructTypeOf<T>;
        }
        else
        {
            return nullptr;
        }
    }
}

// Asserts that T is a valid component and registers its typename which is used as the stable component id.
// The component then has no description. Use LITL_DESCRIBE_COMPONENT instead to also describe its fields.
#define LITL_REGISTER_COMPONENT(T) \
    static_assert(sizeof(T) <= litl::ecs::constants::max_component_size, "Size of component exceeds maximum allowed size."); \
    static_assert(litl::ValidComponentType<T>, "Component fails ValidComponentType check."); \
    template<> struct litl::ComponentRegistration<T> { static constexpr litl::StructType const* structType = litl::getStructType<T>(); }; \
    LITL_REGISTER_TYPE_NAME(T)

#endif