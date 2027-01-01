#ifndef LITL_ENGINE_OBJECTS_MATERIAL_VALUE_H__
#define LITL_ENGINE_OBJECTS_MATERIAL_VALUE_H__

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <string>
#include <type_traits>

#include "litl-core/math/types.hpp"
#include "litl-core/reflection/field.hpp"
#include "litl-core/stringId.hpp"

namespace litl
{
    /// <summary>
    /// The types that a MaterialValue can have. Textures and matrices are not supported.
    /// </summary>
    template<typename T>
    concept MaterialValueType =
        std::is_same_v<T, bool> || std::is_same_v<T, int32_t> || std::is_same_v<T, uint32_t> || std::is_same_v<T, float> ||
        std::is_same_v<T, vec2> || std::is_same_v<T, vec3> || std::is_same_v<T, vec4> || std::is_same_v<T, color>;

    /// <summary>
    /// The value of a single property of a material. Unlike a std::variant this is standard layout, and so can be part of a component.
    /// </summary>
    class MaterialValue final
    {
    public:

        MaterialValue() noexcept = default;

        template<MaterialValueType T>
        MaterialValue(T const& value) noexcept
            : m_kind{ getKind<T>() }
        {
            static_assert(std::is_trivially_copyable_v<T> && (sizeof(T) <= MaxSize));
            std::memcpy(m_data.data(), &value, sizeof(T));
        }

        /// <summary>
        /// Returns the value, or std::nullopt if it is of another type.
        /// </summary>
        template<MaterialValueType T>
        [[nodiscard]] std::optional<T> get() const noexcept
        {
            if (m_kind != getKind<T>())
            {
                return std::nullopt;
            }

            T value{};
            std::memcpy(&value, m_data.data(), sizeof(T));
            return value;
        }

        /// <summary>
        /// Only one of the kinds for the types in MaterialValueType.
        /// </summary>
        [[nodiscard]] FieldKind getKind() const noexcept
        {
            return m_kind;
        }

        // Unused bytes are always zero.
        [[nodiscard]] bool operator==(MaterialValue const& other) const noexcept = default;

        template<MaterialValueType T>
        [[nodiscard]] static constexpr FieldKind getKind() noexcept
        {
            if constexpr (std::is_same_v<T, bool>) { return FieldKind::Bool; }
            else if constexpr (std::is_same_v<T, int32_t>) { return FieldKind::Int32; }
            else if constexpr (std::is_same_v<T, uint32_t>) { return FieldKind::UInt32; }
            else if constexpr (std::is_same_v<T, float>) { return FieldKind::Float; }
            else if constexpr (std::is_same_v<T, vec2>) { return FieldKind::Vec2; }
            else if constexpr (std::is_same_v<T, vec3>) { return FieldKind::Vec3; }
            else if constexpr (std::is_same_v<T, vec4>) { return FieldKind::Vec4; }
            else { return FieldKind::Color; }
        }

    private:

        static constexpr size_t MaxSize = 16u;

        alignas(4) std::array<std::byte, MaxSize> m_data{};
        FieldKind m_kind{ FieldKind::Float };
    };

    /// <summary>
    /// A property of a material that can be changed with a MaterialValue.
    /// </summary>
    struct MaterialPropertyInfo
    {
        std::string name;
        StringId id{};

        /// <summary>
        /// The shader only knows that a property is four numbers. That it is a color comes from the material asset.
        /// </summary>
        FieldKind kind{ FieldKind::Float };
    };
}

#endif
