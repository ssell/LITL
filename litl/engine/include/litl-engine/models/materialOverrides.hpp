#ifndef LITL_ENGINE_MODELS_MATERIAL_OVERRIDES_H__
#define LITL_ENGINE_MODELS_MATERIAL_OVERRIDES_H__

#include <array>
#include <cstdint>
#include <span>
#include <string_view>

#include "litl-core/api.hpp"
#include "litl-core/constants.hpp"
#include "litl-core/stringId.hpp"
#include "litl-ecs/register.hpp"
#include "litl-engine/objects/material/materialValue.hpp"

namespace litl
{
    /// <summary>
    /// A single value of a material that is different for an entity.
    /// </summary>
    struct MaterialOverride
    {
        /// <summary>
        /// See getStringIdName for the name.
        /// </summary>
        StringId property{};

        /// <summary>
        /// Index into the materials of the model, or MaterialOverrides::Fallback.
        /// </summary>
        uint32_t material{ 0u };

        MaterialValue value{};

        [[nodiscard]] bool operator==(MaterialOverride const& other) const noexcept = default;
    };

    /// <summary>
    /// The values of the materials of a model that are different for this entity. All others are those of the material asset.
    ///
    ///     MaterialOverrides overrides{};
    ///     overrides.set("tint", color{ 1.0f, 0.0f, 0.0f });
    ///     commands.addComponent(entity, overrides);
    ///
    /// Used together with a Model. The values are kept here, and the MaterialOverridesManager copies them to the slots of the materials. Values that are
    /// written directly to those slots are lost when this is changed.
    /// </summary>
    class MaterialOverrides final
    {
    public:

        /// <summary>
        /// The values are stored in the component, so that copying it copies them as well.
        /// </summary>
        static constexpr uint32_t MaxCount = 16u;

        /// <summary>
        /// The fallback material of the Model, and not one of its own.
        /// </summary>
        static constexpr uint32_t Fallback = constants::uint32_null_index;

        /// <summary>
        /// Changes a value of the fallback material.
        /// </summary>
        bool set(std::string_view property, MaterialValue const& value) noexcept
        {
            return set(Fallback, property, value);
        }

        /// <summary>
        /// Returns false if there already are MaxCount others. Whether the material has such a property is only known once it is applied.
        /// </summary>
        LITL_API bool set(uint32_t material, std::string_view property, MaterialValue const& value) noexcept;

        /// <summary>
        /// Returns to the value of the material asset. Returns false if the value was not changed.
        /// </summary>
        LITL_API bool reset(uint32_t material, StringId property) noexcept;

        /// <summary>
        /// Returns null if the value is not changed.
        /// </summary>
        [[nodiscard]] LITL_API MaterialValue const* find(uint32_t material, StringId property) const noexcept;

        /// <summary>
        /// In the order that they were first set in.
        /// </summary>
        [[nodiscard]] std::span<MaterialOverride const> getAll() const noexcept
        {
            return std::span{ m_overrides }.first(m_count);
        }

        [[nodiscard]] bool empty() const noexcept { return m_count == 0u; }
        [[nodiscard]] bool full() const noexcept { return m_count == MaxCount; }

        // Those that are not used are always the same.
        [[nodiscard]] bool operator==(MaterialOverrides const& other) const noexcept = default;

    private:

        [[nodiscard]] uint32_t indexOf(uint32_t material, StringId property) const noexcept;

        std::array<MaterialOverride, MaxCount> m_overrides{};
        uint32_t m_count{ 0u };
    };
}

LITL_REGISTER_COMPONENT(litl::MaterialOverrides);

#endif
