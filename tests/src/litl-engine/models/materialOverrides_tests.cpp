#include <format>
#include <string>

#include "tests.hpp"
#include "litl-core/stringIdNames.hpp"
#include "litl-engine/models/materialOverrides.hpp"
#include "litl-engine/objects/material/materialProperties.hpp"
#include "litl-engine/objects/objectPool.hpp"

namespace litl::tests
{
    namespace
    {
        [[nodiscard]] ResourceProperty createProperty(std::string const& name, uint32_t offset, ShaderScalarType type, uint32_t componentCount, ShaderVariableFlag flag) noexcept
        {
            const uint32_t size = 4u * componentCount;

            return ResourceProperty{
                .variable = ShaderVariable{ .scalarType = type, .flag = flag, .scalarSize = 4u, .componentCount = componentCount },
                .offset = offset,
                .size = size,
                .sizePadded = size,
                .hashedName = StringId{ name },
                .name = name
            };
        }
    }

    LITL_TEST_CASE("String ids remember their name", "[core::stringId]")
    {
        const std::string name = "stringIdNames_tests";
        REQUIRE(getStringIdName(StringId{ name }).empty());

        const StringId id = rememberStringId(name);
        REQUIRE(id == StringId{ name });
        REQUIRE(getStringIdName(id) == name);

        const auto view = getStringIdName(id);

        for (uint32_t i = 0u; i < 1000u; ++i)
        {
            rememberStringId(std::format("stringIdNames_tests_{}", i));
        }

        REQUIRE(rememberStringId(name) == id);
        REQUIRE(getStringIdName(id).data() == view.data());     // Still valid after adding others
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Material values keep their type", "[engine::models]")
    {
        REQUIRE(MaterialValue{ true }.get<bool>() == true);
        REQUIRE(MaterialValue{ int32_t{ -5 } }.get<int32_t>() == -5);
        REQUIRE(MaterialValue{ uint32_t{ 5u } }.get<uint32_t>() == 5u);
        REQUIRE(MaterialValue{ 0.25f }.get<float>() == 0.25f);
        REQUIRE(MaterialValue{ vec3{ 1.0f, 2.0f, 3.0f } }.get<vec3>() == vec3{ 1.0f, 2.0f, 3.0f });
        REQUIRE(MaterialValue{ color{ 1.0f, 2.0f, 3.0f, 4.0f } }.get<color>() == color{ 1.0f, 2.0f, 3.0f, 4.0f });

        REQUIRE(!MaterialValue{ 1.0f }.get<uint32_t>().has_value());
        REQUIRE(!MaterialValue{ vec4{ 1.0f, 1.0f, 1.0f, 1.0f } }.get<color>().has_value());
        REQUIRE(MaterialValue{ 0.0f } != MaterialValue{ uint32_t{ 0u } });
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Material overrides are set and reset", "[engine::models]")
    {
        MaterialOverrides overrides{};

        REQUIRE(overrides.set("tint", color{ 1.0f, 0.0f, 0.0f }));
        REQUIRE(overrides.set("roughnessFactor", 0.5f));
        REQUIRE(overrides.set(2u, "roughnessFactor", 0.75f));           // Same property, in another material
        REQUIRE(overrides.set("roughnessFactor", 0.25f));               // Replaces the first
        REQUIRE(overrides.getAll().size() == 3u);

        REQUIRE(*overrides.find(MaterialOverrides::Fallback, "roughnessFactor"_sid) == MaterialValue{ 0.25f });
        REQUIRE(*overrides.find(2u, "roughnessFactor"_sid) == MaterialValue{ 0.75f });
        REQUIRE(overrides.find(1u, "roughnessFactor"_sid) == nullptr);
        REQUIRE(getStringIdName(overrides.getAll()[0].property) == "tint");

        REQUIRE(overrides.reset(MaterialOverrides::Fallback, "tint"_sid));
        REQUIRE(!overrides.reset(MaterialOverrides::Fallback, "tint"_sid));
        REQUIRE(overrides.getAll().size() == 2u);
        REQUIRE(overrides.getAll()[0].value == MaterialValue{ 0.25f });     // The order of the others stays the same

        REQUIRE(overrides.reset(MaterialOverrides::Fallback, "roughnessFactor"_sid));
        REQUIRE(overrides.reset(2u, "roughnessFactor"_sid));
        REQUIRE(overrides.empty());
        REQUIRE(overrides == MaterialOverrides{});                          // Nothing is left behind, as this is compared each frame
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Material overrides have a maximum", "[engine::models]")
    {
        MaterialOverrides overrides{};

        for (uint32_t i = 0u; i < MaterialOverrides::MaxCount; ++i)
        {
            REQUIRE(!overrides.full());
            REQUIRE(overrides.set(std::format("property{}", i), static_cast<float>(i)));
        }

        const MaterialOverrides before = overrides;
        REQUIRE(overrides.full());
        REQUIRE(!overrides.set("other", 1.0f));
        REQUIRE(overrides == before);
        REQUIRE(overrides.set("property3", 1.5f));                          // Those that are already changed still can be
        REQUIRE(*overrides.find(MaterialOverrides::Fallback, "property3"_sid) == MaterialValue{ 1.5f });
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Material properties are listed with their type and default", "[engine::material]")
    {
        using Flag = ShaderVariableFlagBits;

        ObjectPool objectPool{};
        MaterialProperties properties{};

        REQUIRE(properties.configure(MaterialPropertyReflection{
            .sizeBytes = 64u,
            .properties = {
                createProperty("tint", 0u, ShaderScalarType::Float, 4u, Flag::Float | Flag::Vector),
                createProperty("offset", 16u, ShaderScalarType::Float, 4u, Flag::Float | Flag::Vector),
                createProperty("baseColor", 32u, ShaderScalarType::Integer, 1u, Flag::Int | Flag::Unsigned),
                createProperty("mode", 36u, ShaderScalarType::Integer, 1u, Flag::Int | Flag::Unsigned),
                createProperty("roughness", 40u, ShaderScalarType::Float, 1u, Flag::Float),
                createProperty("glow", 44u, ShaderScalarType::Float, 3u, Flag::Float | Flag::Vector) }
            }, 2u, objectPool));

        properties.markAsColor("tint"_sid);
        properties.markAsColor("glow"_sid);
        properties.markAsInteger("mode"_sid);
        REQUIRE(properties.setColor("tint"_sid, color{ 1.0f, 0.5f, 0.25f, 1.0f }, {}, true));
        REQUIRE(properties.setFloat("roughness"_sid, 0.75f, {}, true));
        REQUIRE(properties.setColor("glow"_sid, color{ 1.0f, 2.0f, 3.0f, 0.0f }, {}, true));

        REQUIRE(properties.getInfos().empty());
        REQUIRE(!properties.resetSlot({}));
        properties.setReady();

        const auto infos = properties.getInfos();
        REQUIRE(infos.size() == 5u);                // Not the texture
        REQUIRE((infos[0].name == "tint" && infos[0].kind == FieldKind::Color));
        REQUIRE((infos[1].name == "offset" && infos[1].kind == FieldKind::Vec4));
        REQUIRE((infos[2].name == "mode" && infos[2].kind == FieldKind::UInt32));
        REQUIRE((infos[3].name == "roughness" && infos[3].kind == FieldKind::Float));
        REQUIRE((infos[4].name == "glow" && infos[4].kind == FieldKind::Color));

        REQUIRE(properties.getDefaultValue("tint"_sid) == MaterialValue{ color{ 1.0f, 0.5f, 0.25f, 1.0f } });
        REQUIRE(properties.getDefaultValue("roughness"_sid) == MaterialValue{ 0.75f });
        REQUIRE(properties.getDefaultValue("glow"_sid) == MaterialValue{ color{ 1.0f, 2.0f, 3.0f, 1.0f } });    // Only three in the shader
        REQUIRE(!properties.getDefaultValue("baseColor"_sid).has_value());

        const auto slot = properties.allocateSlot();
        REQUIRE(properties.setValue("roughness"_sid, 0.5f, slot));
        REQUIRE(!properties.setValue("roughness"_sid, uint32_t{ 1u }, slot));
        REQUIRE(!properties.setValue("baseColor"_sid, uint32_t{ 1u }, slot));
        REQUIRE(!properties.setValue("unknown"_sid, 0.5f, slot));

        const auto readRoughness = [&]
            {
                std::vector<MaterialPropertyBlockPointer> blocks{};
                properties.gatherDirtyBlocks(blocks);
                float value = 0.0f;
                std::memcpy(&value, blocks.at(0).sourcePtr.data() + (slot.index * 64u) + 40u, sizeof(float));
                return value;
            };

        REQUIRE(readRoughness() == 0.5f);
        REQUIRE(properties.resetSlot(slot));
        REQUIRE(readRoughness() == 0.75f);
    } LITL_END_TEST_CASE
}
