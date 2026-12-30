#ifndef LITL_CORE_REFLECTION_DESCRIBE_ENUM_H__
#define LITL_CORE_REFLECTION_DESCRIBE_ENUM_H__

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <type_traits>

namespace litl
{
    /// <summary>
    /// Names the values of an enum. Specialized with LITL_DESCRIBE_ENUM, next to the enum.
    /// </summary>
    template<typename E>
    struct EnumDescription;

    template<typename E>
    concept DescribedEnum = std::is_enum_v<E> && requires { EnumDescription<E>::values; };

    template<typename E>
    struct EnumValueName
    {
        E value;
        std::string_view name;
    };

    namespace reflection_detail
    {
        // Never defined. Calling one while compiling is an error that has the name of the function in it.
        void error_name_is_empty();
        void error_name_is_used_twice();
        void error_value_is_used_twice();
    }

    /// <summary>
    /// Checks and returns the values of an enum. See EnumDescription.
    /// 
    /// If the enum ends with a "Count", then all values before it must be described.
    /// </summary>
    template<typename E, size_t N> requires std::is_enum_v<E>
    consteval std::array<EnumValueName<E>, N> describeEnum(EnumValueName<E> const (&values)[N]) noexcept
    {
        if constexpr (requires { E::Count; })
        {
            static_assert(N == static_cast<size_t>(E::Count), "The description of this enum does not have all of its values.");
        }

        for (size_t i = 0u; i < N; ++i)
        {
            if (values[i].name.empty())
            {
                reflection_detail::error_name_is_empty();
            }

            for (size_t j = 0u; j < i; ++j)
            {
                if (values[i].name == values[j].name)
                {
                    reflection_detail::error_name_is_used_twice();
                }

                if (values[i].value == values[j].value)
                {
                    reflection_detail::error_value_is_used_twice();
                }
            }
        }

        return std::to_array(values);
    }

    /// <summary>
    /// Returns the described name of the value, or an empty string if it has none.
    /// </summary>
    template<DescribedEnum E>
    [[nodiscard]] constexpr std::string_view enumToName(E value) noexcept
    {
        for (auto const& entry : EnumDescription<E>::values)
        {
            if (entry.value == value)
            {
                return entry.name;
            }
        }

        return {};
    }

    /// <summary>
    /// Returns the value with the described name, or std::nullopt if there is none.
    /// </summary>
    template<DescribedEnum E>
    [[nodiscard]] constexpr std::optional<E> enumFromName(std::string_view name) noexcept
    {
        for (auto const& entry : EnumDescription<E>::values)
        {
            if (entry.name == name)
            {
                return entry.value;
            }
        }

        return std::nullopt;
    }

    /// <summary>
    /// A described enum for code that does not know its type, such as the inspector. Values are passed as void pointers to the enum.
    /// </summary>
    struct EnumType
    {
        size_t valueCount;

        /// <summary>
        /// Returns the name at the index, in the order that they were described in. The index must be less than valueCount.
        /// </summary>
        std::string_view (*nameAt)(size_t index) noexcept;

        /// <summary>
        /// Returns the name of the value, or an empty string if it has none.
        /// </summary>
        std::string_view (*toName)(void const* value) noexcept;

        /// <summary>
        /// Sets the value to the one with the name. Returns false, and leaves the value as it is, if there is none.
        /// </summary>
        bool (*fromName)(std::string_view name, void* value) noexcept;
    };

    template<DescribedEnum E>
    inline constexpr EnumType EnumTypeOf{
        .valueCount = EnumDescription<E>::values.size(),
        .nameAt = [](size_t index) noexcept { return EnumDescription<E>::values[index].name; },
        .toName = [](void const* value) noexcept { return enumToName(*static_cast<E const*>(value)); },
        .fromName = [](std::string_view name, void* value) noexcept
            {
                const auto found = enumFromName<E>(name);

                if (found.has_value())
                {
                    *static_cast<E*>(value) = *found;
                }

                return found.has_value();
            }
    };
}

/// <summary>
/// Names the values of an enum. Used outside of any namespace, and after the enum:
/// 
///     LITL_DESCRIBE_ENUM(litl::ToneMapper,
///         LITL_ENUM_VALUE(None, "None"),
///         LITL_ENUM_VALUE(ACES, "ACES"));
/// 
/// The names are used in files. So a value can be renamed in C++, but not here.
/// </summary>
#define LITL_DESCRIBE_ENUM(Type, ...)                                                   \
    template<> struct litl::EnumDescription<Type>                                       \
    {                                                                                   \
        using Self = Type;                                                              \
        static constexpr auto values = litl::describeEnum<Type>({ __VA_ARGS__ });       \
    }

/// <summary>
/// A value of the enum, without the name of the enum itself, and the name to use for it. Only for use in LITL_DESCRIBE_ENUM.
/// </summary>
#define LITL_ENUM_VALUE(Value, Name) { Self::Value, Name }

#endif
