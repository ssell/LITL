#ifndef LITL_CORE_TYPES_H__
#define LITL_CORE_TYPES_H__

#include <cstdint>
#include <string_view>

#include "litl-core/api.hpp"

namespace litl
{
    /**
     * Various type-based utilities as RTTI is disabled for LITL.
     */

    // -------------------------------------------------------------------------------------
    // TypeId
    // -------------------------------------------------------------------------------------

    /// <summary>
    /// Unique id valid for a single application lifetime. Not stable between runs.
    /// For cross-application stable identifiers, see TypeName.
    /// </summary>
    using TypeId = uint32_t;

    /// <summary>
    /// Returns the TypeId that belongs to the key, and creates it if this is the first time the key is seen.
    /// </summary>
    LITL_API TypeId find_or_create_type_id__(std::string_view typeKey) noexcept;

    /// <summary>
    /// A string that is unique to the type, and the same in every module (executable or DLL). Not meant to be read by people.
    /// It is the decorated name of this function, which includes T. Unlike type_name, the type does not have to be registered.
    /// </summary>
    template<typename T>
    constexpr std::string_view type_key__() noexcept
    {
#if defined(_MSC_VER)
        return __FUNCDNAME__;           // Also differs for types with the same name in the anonymous namespaces of different files. __FUNCSIG__ does not.
#else
        return __PRETTY_FUNCTION__;
#endif
    }

    /// <summary>
    /// Retrieve the TypeId for the type.
    /// 
    /// Each module has its own copy of the static below, so it can only be a cache. The ids themselves are handed out by the engine.
    /// </summary>
    /// <typeparam name="T"></typeparam>
    /// <returns></returns>
    template<typename T>
    TypeId type_id() noexcept
    {
        static const TypeId id = find_or_create_type_id__(type_key__<T>());
        return id;
    }

    // -------------------------------------------------------------------------------------
    // TypeName
    // -------------------------------------------------------------------------------------

    /// <summary>
    /// Base TypeName template. Left undefined so any call to typeName<T>() that has
    /// not been explicitly registered will result in a compile-time error.
    /// </summary>
    /// <typeparam name="T"></typeparam>
    template<typename T>
    struct TypeName;

    /// <summary>
    /// Has a name been registered for the type?
    /// </summary>
    template<typename T>
    concept NamedType = requires { TypeName<T>::value; };

    /// <summary>
    /// Retrieves the name associated with the specified type.
    /// Will result in a compile-time error if no name has been mapped.
    /// </summary>
    /// <typeparam name="T"></typeparam>
    /// <returns></returns>
    template<typename T>
    constexpr std::string_view type_name() noexcept
    {
        return TypeName<T>::value;
    }
}

// Typically needs to be called outside of any enclosing namespace.
#define LITL_REGISTER_TYPE_NAME(T) template<> struct litl::TypeName<T> { static constexpr std::string_view value = #T; };                                                \

#endif