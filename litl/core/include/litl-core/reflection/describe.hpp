#ifndef LITL_CORE_REFLECTION_DESCRIBE_H__
#define LITL_CORE_REFLECTION_DESCRIBE_H__

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string_view>
#include <type_traits>

#include "litl-core/math/types.hpp"
#include "litl-core/reflection/describeEnum.hpp"
#include "litl-core/reflection/field.hpp"

namespace litl
{
    // -------------------------------------------------------------------------------------
    // Description
    // -------------------------------------------------------------------------------------

    /// <summary>
    /// Lists the fields of a type, for the inspector and for files. Specialized with LITL_DESCRIBE, next to the type.
    /// This is all done while compiling. Each module (executable or DLL) has its own copy, which is fine as they are constants.
    /// </summary>
    template<typename T>
    struct Description;

    template<typename T>
    concept Described = requires { Description<T>::fields; };

    template<Described T>
    inline constexpr StructType StructTypeOf{ .fields = Description<T>::fields };

    // -------------------------------------------------------------------------------------
    // Field Types
    // -------------------------------------------------------------------------------------

    /// <summary>
    /// The kind of a type that is neither an enum nor a described struct. Specialize this to add another one.
    /// </summary>
    template<typename T>
    struct FieldKindOf;

    template<> struct FieldKindOf<bool>     { static constexpr FieldKind value = FieldKind::Bool; };
    template<> struct FieldKindOf<int32_t>  { static constexpr FieldKind value = FieldKind::Int32; };
    template<> struct FieldKindOf<uint32_t> { static constexpr FieldKind value = FieldKind::UInt32; };
    template<> struct FieldKindOf<float>    { static constexpr FieldKind value = FieldKind::Float; };
    template<> struct FieldKindOf<vec2>     { static constexpr FieldKind value = FieldKind::Vec2; };
    template<> struct FieldKindOf<vec3>     { static constexpr FieldKind value = FieldKind::Vec3; };
    template<> struct FieldKindOf<vec4>     { static constexpr FieldKind value = FieldKind::Vec4; };
    template<> struct FieldKindOf<quat>     { static constexpr FieldKind value = FieldKind::Quat; };
    template<> struct FieldKindOf<color>    { static constexpr FieldKind value = FieldKind::Color; };

    template<typename T>
    [[nodiscard]] consteval FieldType getFieldType() noexcept
    {
        if constexpr (requires { FieldKindOf<T>::value; })
        {
            return FieldType{ .kind = FieldKindOf<T>::value, .key = type_key__<T>() };
        }
        else if constexpr (std::is_enum_v<T>)
        {
            static_assert(DescribedEnum<T>, "This field is an enum without an EnumDescription. Add one next to the enum.");
            return FieldType{ .kind = FieldKind::Enum, .key = type_key__<T>(), .enumType = &EnumTypeOf<T> };
        }
        else
        {
            static_assert(Described<T>, "This field is of a type without a Description. Add one next to the type, or use skip for this field.");
            return FieldType{ .kind = FieldKind::Struct, .key = type_key__<T>(), .structType = &StructTypeOf<T> };
        }
    }

    // -------------------------------------------------------------------------------------
    // Entries of a description
    // -------------------------------------------------------------------------------------

    namespace reflection_detail
    {
        /// <summary>
        /// The field of an Owner. The Owner and Member are only needed to check the description.
        /// The Member is null for a property, as it is not known which member that uses.
        /// </summary>
        template<typename Owner, auto Member>
        struct FieldEntry
        {
            using OwnerType = Owner;
            using MemberConstant = std::integral_constant<decltype(Member), Member>;
            static constexpr size_t FieldCount = 1u;
            Field field;
        };

        template<typename Owner, auto Member>
        struct SkippedEntry
        {
            using OwnerType = Owner;
            using MemberConstant = std::integral_constant<decltype(Member), Member>;
            static constexpr size_t FieldCount = 0u;
        };

        /// <summary>
        /// Is the member of the entry not used by any other entry? Always true for properties.
        /// </summary>
        template<typename Entry, typename... Entries>
        inline constexpr bool IsMemberUsedOnce =
            std::is_same_v<typename Entry::MemberConstant, std::integral_constant<std::nullptr_t, nullptr>> ||
            ((std::is_same_v<typename Entry::MemberConstant, typename Entries::MemberConstant> ? 1u : 0u) + ... + 0u) == 1u;

        template<typename T>
        struct MemberTraits;

        template<typename Owner, typename Value>
        struct MemberTraits<Value Owner::*>
        {
            using OwnerType = Owner;
            using ValueType = Value;
        };

        template<typename T>
        struct FunctionTraits;

        // A const member function without parameters
        template<typename Owner, typename Value, bool IsNoexcept>
        struct FunctionTraits<Value (Owner::*)() const noexcept(IsNoexcept)>
        {
            using OwnerType = Owner;
            using ValueType = std::remove_cvref_t<Value>;
        };

        // The call operator of a lambda with the object as its parameter
        template<typename Lambda, typename Owner, typename Value, bool IsNoexcept>
        struct FunctionTraits<Value (Lambda::*)(Owner const&) const noexcept(IsNoexcept)>
        {
            using OwnerType = Owner;
            using ValueType = std::remove_cvref_t<Value>;
        };

        template<typename Getter>
        struct GetterTraits : FunctionTraits<decltype(&Getter::operator())> {};

        template<typename Getter> requires std::is_member_function_pointer_v<Getter>
        struct GetterTraits<Getter> : FunctionTraits<Getter> {};

        /// <summary>
        /// Can be converted to anything, and so be used to initialize any member. Only used while compiling, and so not defined.
        /// </summary>
        struct AnyValue
        {
            template<typename T>
            constexpr operator T() const noexcept;
        };

        /// <summary>
        /// Returns the number of members of a plain struct, by trying how many values it can be initialized with.
        /// Does not work with C arrays, each element of which is counted. A std::array counts as one member.
        /// </summary>
        template<typename T, typename... Values>
        [[nodiscard]] consteval size_t getMemberCount() noexcept
        {
            if constexpr (requires { T{ Values{}..., AnyValue{} }; })
            {
                return getMemberCount<T, Values..., AnyValue>();
            }
            else
            {
                return sizeof...(Values);
            }
        }
    }

    /// <summary>
    /// Describes a public member.
    /// </summary>
    template<auto Member> requires std::is_member_object_pointer_v<decltype(Member)>
    [[nodiscard]] consteval auto field(std::string_view name, FieldHints hints = {}) noexcept
    {
        using Owner = typename reflection_detail::MemberTraits<decltype(Member)>::OwnerType;
        using Value = typename reflection_detail::MemberTraits<decltype(Member)>::ValueType;

        return reflection_detail::FieldEntry<Owner, Member>{ Field{
            .name = name,
            .type = getFieldType<Value>(),
            .hints = hints,
            .read = [](void const* object, void* value) { *static_cast<Value*>(value) = static_cast<Owner const*>(object)->*Member; },
            .write = [](void* object, void const* value) { static_cast<Owner*>(object)->*Member = *static_cast<Value const*>(value); },
            .withCopy = [](void const* object, Field::CopyCallback callback, void* context)
                {
                    Value value = static_cast<Owner const*>(object)->*Member;
                    callback(&value, context);
                }
        } };
    }

    /// <summary>
    /// Describes a value that has a getter and setter. These are either member functions, or lambdas that get the object as their first parameter.
    /// A lambda is needed if a member function has overloads, as it is then not known which one is meant:
    /// 
    ///     property<[](Lamp const& lamp) { return lamp.getAngle(); }, &Lamp::setAngle>("angle")
    /// </summary>
    template<auto Getter, auto Setter>
    [[nodiscard]] consteval auto property(std::string_view name, FieldHints hints = {}) noexcept
    {
        using Owner = typename reflection_detail::GetterTraits<std::remove_cv_t<decltype(Getter)>>::OwnerType;
        using Value = typename reflection_detail::GetterTraits<std::remove_cv_t<decltype(Getter)>>::ValueType;

        static_assert(std::is_invocable_v<decltype(Setter), Owner&, Value const&>, "The setter does not accept the type that the getter returns.");

        return reflection_detail::FieldEntry<Owner, nullptr>{ Field{
            .name = name,
            .type = getFieldType<Value>(),
            .hints = hints,
            .read = [](void const* object, void* value) { *static_cast<Value*>(value) = std::invoke(Getter, *static_cast<Owner const*>(object)); },
            .write = [](void* object, void const* value) { std::invoke(Setter, *static_cast<Owner*>(object), *static_cast<Value const*>(value)); },
            .withCopy = [](void const* object, Field::CopyCallback callback, void* context)
                {
                    Value value = std::invoke(Getter, *static_cast<Owner const*>(object));
                    callback(&value, context);
                }
        } };
    }

    /// <summary>
    /// Leaves out a member on purpose, such as one that only has a meaning while running. Members that are not mentioned at all are an error.
    /// </summary>
    template<auto Member> requires std::is_member_object_pointer_v<decltype(Member)>
    [[nodiscard]] consteval auto skip() noexcept
    {
        return reflection_detail::SkippedEntry<typename reflection_detail::MemberTraits<decltype(Member)>::OwnerType, Member>{};
    }

    /// <summary>
    /// Checks and returns the fields of a type. See Description.
    /// 
    /// All members of a plain struct must be described or skipped. This can not be checked for types with private members or constructors,
    /// as the number of their members is not known.
    /// </summary>
    template<typename T, typename... Entries>
    [[nodiscard]] consteval auto describe(Entries... entries) noexcept
    {
        static_assert((std::is_same_v<typename Entries::OwnerType, T> && ...), "The description has a field that belongs to another type.");
        static_assert((reflection_detail::IsMemberUsedOnce<Entries, Entries...> && ...), "The description has the same member more than once.");

        if constexpr (std::is_aggregate_v<T>)
        {
            static_assert(sizeof...(Entries) == reflection_detail::getMemberCount<T>(), "The description does not have all members of the type. Add the missing ones, or use skip to leave them out.");
        }

        constexpr size_t fieldCount = (Entries::FieldCount + ... + 0u);
        std::array<Field, fieldCount> fields{};
        size_t index = 0u;

        const auto addEntry = [&]<typename Entry>(Entry const& entry)
        {
            if constexpr (Entry::FieldCount == 1u)
            {
                if (entry.field.name.empty())
                {
                    reflection_detail::error_name_is_empty();
                }

                for (size_t i = 0u; i < index; ++i)
                {
                    if (fields[i].name == entry.field.name)
                    {
                        reflection_detail::error_name_is_used_twice();
                    }
                }

                fields[index++] = entry.field;
            }
        };

        (addEntry(entries), ...);
        return fields;
    }
}

/// <summary>
/// Lists the fields of a type, for the inspector and for files. Used outside of any namespace, and after the type:
/// 
///     LITL_DESCRIBE(litl::Lamp,
///         LITL_FIELD(intensity, { .min = 0.0f, .unit = "cd" }),
///         LITL_PROPERTY("angle", getAngle, setAngle),
///         LITL_SKIP(cachedValue));
/// 
/// Self is the type being described. The functions that the macros use can also be called directly, see LITL_FIELD.
/// </summary>
#define LITL_DESCRIBE(Type, ...)                                                        \
    template<> struct litl::Description<Type>                                           \
    {                                                                                   \
        using Self = Type;                                                              \
        static constexpr auto fields = litl::describe<Type>(__VA_ARGS__);               \
    }

/// <summary>
/// A public member, optionally followed by its FieldHints. Only for use in LITL_DESCRIBE.
/// 
/// The name of the member is also its name in files. To rename the member and still be able to read existing files, keep the old name with:
/// 
///     litl::field<&Self::newName>("oldName")
/// </summary>
#define LITL_FIELD(Member, ...) litl::field<&Self::Member>(#Member __VA_OPT__(,) __VA_ARGS__)

/// <summary>
/// A value with a getter and setter, optionally followed by its FieldHints. Only for use in LITL_DESCRIBE.
/// The getter may have overloads, in which case the const one is used. The setter may not.
/// </summary>
#define LITL_PROPERTY(Name, Getter, Setter, ...) \
    litl::property<[](Self const& self) { return self.Getter(); }, &Self::Setter>(Name __VA_OPT__(,) __VA_ARGS__)

/// <summary>
/// A public member that is left out on purpose. Only for use in LITL_DESCRIBE.
/// </summary>
#define LITL_SKIP(Member) litl::skip<&Self::Member>()

#endif
