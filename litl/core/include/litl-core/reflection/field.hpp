#ifndef LITL_CORE_REFLECTION_FIELD_H__
#define LITL_CORE_REFLECTION_FIELD_H__

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <type_traits>
#include <utility>

#include "litl-core/reflection/describeEnum.hpp"
#include "litl-core/types.hpp"

namespace litl
{
    /// <summary>
    /// What the value of a field is, and so how to show it or write it to a file.
    /// </summary>
    enum class FieldKind : uint8_t
    {
        Bool,
        Int32,
        UInt32,
        Float,
        Vec2,
        Vec3,
        Vec4,
        Quat,
        Color,
        Text,           // A ShortText
        Enum,           // See FieldType::enumType
        Struct          // Has fields of its own. See FieldType::structType.
    };

    struct StructType;

    /// <summary>
    /// The type of the value of a field.
    /// </summary>
    struct FieldType
    {
        FieldKind kind;

        /// <summary>
        /// Is the same in each module, whereas the address of a FieldType is not. See type_key__.
        /// </summary>
        std::string_view key;

        /// <summary>
        /// Null unless the kind is Enum.
        /// </summary>
        EnumType const* enumType{ nullptr };

        /// <summary>
        /// Null unless the kind is Struct.
        /// </summary>
        StructType const* structType{ nullptr };
    };

    /// <summary>
    /// What a text field is for. An editor can then offer the names to choose from.
    /// </summary>
    enum class TextContent : uint32_t
    {
        Any = 0u,
        ModelAsset = 1u,            // The name of a model, such as "litl/models/cube"
        MaterialAsset = 2u          // The name of a material
    };

    /// <summary>
    /// Optional information about a field. This is for whoever shows or saves the field, and is not enforced by the field itself.
    /// </summary>
    struct FieldHints
    {
        std::optional<float> min{};
        std::optional<float> max{};

        /// <summary>
        /// Such as "cd" or "lux". Only for display.
        /// </summary>
        std::string_view unit{};

        /// <summary>
        /// Can be seen in the inspector, but not changed.
        /// </summary>
        bool readOnly{ false };

        /// <summary>
        /// Is not written to files.
        /// </summary>
        bool notSaved{ false };

        /// <summary>
        /// Only for text fields.
        /// </summary>
        TextContent text{ TextContent::Any };
    };

    /// <summary>
    /// A single value of a described type. The object is passed as a void pointer, and must be of the type that the field belongs to.
    /// 
    /// Values are always copied in and out, even if the field is a plain member. This way there is only one way to change a value,
    /// and it is not possible to bypass the setter of those that have one.
    /// </summary>
    struct Field
    {
        using CopyCallback = void (*)(void* value, void* context);

        /// <summary>
        /// The name in both the inspector and in files. Existing files no longer have the field if it is renamed.
        /// </summary>
        std::string_view name;

        FieldType type;
        FieldHints hints;

        /// <summary>
        /// Assigns the value of the field to the value being pointed to, which must be of the type of the field.
        /// </summary>
        void (*read)(void const* object, void* value);

        /// <summary>
        /// Assigns the value being pointed to, which must be of the type of the field, to the field.
        /// </summary>
        void (*write)(void* object, void const* value);

        /// <summary>
        /// Calls the callback with a copy of the value. For callers that can not create the value themselves. See inspect and edit.
        /// </summary>
        void (*withCopy)(void const* object, CopyCallback callback, void* context);

        /// <summary>
        /// Is the value of the field of type T?
        /// </summary>
        template<typename T>
        [[nodiscard]] constexpr bool is() const noexcept
        {
            return type.key == type_key__<T>();
        }

        /// <summary>
        /// Returns the value, or std::nullopt if the field is not of type T.
        /// </summary>
        template<typename T>
        [[nodiscard]] std::optional<T> get(void const* object) const
        {
            if (!is<T>())
            {
                return std::nullopt;
            }

            T value{};
            read(object, &value);
            return value;
        }

        /// <summary>
        /// Sets the value. Returns false, and changes nothing, if the field is not of type T.
        /// </summary>
        template<typename T>
        bool set(void* object, T const& value) const
        {
            if (!is<T>())
            {
                return false;
            }

            write(object, &value);
            return true;
        }

        /// <summary>
        /// Calls the function with a (void const*) to a copy of the value. If this is a struct, then that is the object to use with its fields.
        /// </summary>
        template<typename Func>
        void inspect(void const* object, Func&& func) const
        {
            withCopy(object, [](void* value, void* context) { (*static_cast<std::remove_reference_t<Func>*>(context))(static_cast<void const*>(value)); }, toContext(func));
        }

        /// <summary>
        /// Calls the function with a (void*) to a copy of the value, and writes it back if the function returns true.
        /// Only return true if something has changed, as setters may do more than only assign the value.
        /// </summary>
        template<typename Func>
        void edit(void* object, Func&& func) const
        {
            inspectCopy(object, [&](void* value)
                {
                    if (func(value))
                    {
                        write(object, value);
                    }
                });
        }

    private:

        template<typename Func>
        void inspectCopy(void const* object, Func&& func) const
        {
            withCopy(object, [](void* value, void* context) { (*static_cast<std::remove_reference_t<Func>*>(context))(value); }, toContext(func));
        }

        template<typename Func>
        [[nodiscard]] static void* toContext(Func& func) noexcept
        {
            return const_cast<void*>(static_cast<void const*>(std::addressof(func)));
        }
    };

    /// <summary>
    /// The fields of a described type, in the order that they were described in.
    /// </summary>
    struct StructType
    {
        std::span<Field const> fields;

        /// <summary>
        /// Returns the field with the name, or null if there is none.
        /// </summary>
        [[nodiscard]] constexpr Field const* findField(std::string_view name) const noexcept
        {
            for (auto const& field : fields)
            {
                if (field.name == name)
                {
                    return &field;
                }
            }

            return nullptr;
        }
    };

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
}

#endif
