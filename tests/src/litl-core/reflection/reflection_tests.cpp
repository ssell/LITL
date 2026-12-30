#include <string>
#include <vector>

#include "tests.hpp"
#include "litl-core/reflection.hpp"

namespace litl::tests
{
    namespace
    {
        enum class Shape : uint8_t
        {
            Circle = 0u,
            Squaer = 1u,        // Misspelled on purpose, see its name below
            Count
        };

        /// <summary>
        /// Values that are neither in order nor start at 0, and no Count.
        /// </summary>
        enum class Signed : int32_t
        {
            Negative = -5,
            Large = 1000
        };

        struct Falloff
        {
            float start{ 1.0f };
            float end{ 2.0f };

            bool operator==(Falloff const&) const = default;
        };

        struct Lamp
        {
            static constexpr float MaxIntensity = 100.0f;       // Is not a member as far as the description is concerned

            bool enabled{ true };
            int32_t offset{ -3 };
            uint32_t count{ 4u };
            float intensity{ 5.0f };
            vec2 size{ 1.0f, 2.0f };
            vec3 position{ 1.0f, 2.0f, 3.0f };
            vec4 plane{ 1.0f, 2.0f, 3.0f, 4.0f };
            quat rotation{ quat::identity() };
            color tint{ 0.1f, 0.2f, 0.3f, 0.4f };
            Shape shape{ Shape::Circle };
            Falloff falloff{};
            void* cache{ nullptr };
        };

        /// <summary>
        /// Like Transform: private members, setters that update a version, and a getter with overloads.
        /// </summary>
        class Versioned
        {
        public:

            [[nodiscard]] float getScale() const noexcept { return m_scale; }
            void setScale(float scale) noexcept { m_scale = scale; ++m_version; }

            [[nodiscard]] vec3 const& getPosition() const noexcept { return m_position; }
            [[nodiscard]] vec3& getPosition() noexcept { return m_position; }
            void setPosition(vec3 position) noexcept { m_position = position; ++m_version; }

            [[nodiscard]] Falloff getFalloff() const { return m_falloff; }
            void setFalloff(Falloff const& falloff) { m_falloff = falloff; ++m_version; }

            [[nodiscard]] uint32_t getVersion() const noexcept { return m_version; }

        private:

            float m_scale{ 1.0f };
            vec3 m_position{ 0.0f, 0.0f, 0.0f };
            Falloff m_falloff{};
            uint32_t m_version{ 0u };
        };

        class Renamed
        {
        public:

            float newName{ 1.0f };
            float other{ 2.0f };

            [[nodiscard]] float getDoubled() const noexcept { return other * 2.0f; }
            void setDoubled(float doubled) noexcept { other = doubled * 0.5f; }

        private:

            [[maybe_unused]] float m_hidden{ 0.0f };
        };
    }
}

LITL_DESCRIBE_ENUM(litl::tests::Shape,
    LITL_ENUM_VALUE(Circle, "Circle"),
    LITL_ENUM_VALUE(Squaer, "Square"));

LITL_DESCRIBE_ENUM(litl::tests::Signed,
    LITL_ENUM_VALUE(Large, "Large"),
    LITL_ENUM_VALUE(Negative, "Negative"));

LITL_DESCRIBE(litl::tests::Falloff,
    LITL_FIELD(start),
    LITL_FIELD(end));

LITL_DESCRIBE(litl::tests::Lamp,
    LITL_FIELD(enabled),
    LITL_FIELD(offset),
    LITL_FIELD(count, { .readOnly = true, .notSaved = true }),
    LITL_FIELD(intensity, { .min = 0.0f, .max = Self::MaxIntensity, .unit = "cd" }),
    LITL_FIELD(size),
    LITL_FIELD(position),
    LITL_FIELD(plane),
    LITL_FIELD(rotation),
    LITL_FIELD(tint),
    LITL_FIELD(shape),
    LITL_FIELD(falloff),
    LITL_SKIP(cache));

LITL_DESCRIBE(litl::tests::Versioned,
    LITL_PROPERTY("scale", getScale, setScale, { .min = 0.0f }),
    LITL_PROPERTY("position", getPosition, setPosition),
    LITL_PROPERTY("falloff", getFalloff, setFalloff));

// Without the macros, for a member that was renamed but has to keep its name in files.
LITL_DESCRIBE(litl::tests::Renamed,
    litl::field<&Self::newName>("oldName", { .unit = "m" }),
    litl::property<&Self::getDoubled, &Self::setDoubled>("doubled"),
    LITL_FIELD(other));

namespace litl::tests
{
    // The descriptions are constants.
    static_assert(StructTypeOf<Lamp>.fields.size() == 11u);
    static_assert(StructTypeOf<Lamp>.findField("intensity")->hints.max == 100.0f);
    static_assert(enumToName(Shape::Squaer) == "Square");

    static_assert(Described<Lamp>);
    static_assert(!Described<float>);
    static_assert(DescribedEnum<Shape>);
    static_assert(!DescribedEnum<FieldKind>);

    // What the check for missing members relies on.
    struct EmptyStruct {};
    struct MixedStruct { std::array<float, 4> values; Falloff falloff; std::string text; void (*function)(); };
    static_assert(reflection_detail::getMemberCount<EmptyStruct>() == 0u);
    static_assert(reflection_detail::getMemberCount<Falloff>() == 2u);
    static_assert(reflection_detail::getMemberCount<Lamp>() == 12u);
    static_assert(reflection_detail::getMemberCount<MixedStruct>() == 4u);

    LITL_TEST_CASE("Fields are listed in order", "[core::reflection]")
    {
        constexpr std::array names{ "enabled", "offset", "count", "intensity", "size", "position", "plane", "rotation", "tint", "shape", "falloff" };
        constexpr std::array kinds{
            FieldKind::Bool, FieldKind::Int32, FieldKind::UInt32, FieldKind::Float, FieldKind::Vec2, FieldKind::Vec3,
            FieldKind::Vec4, FieldKind::Quat, FieldKind::Color, FieldKind::Enum, FieldKind::Struct };

        const auto fields = StructTypeOf<Lamp>.fields;
        REQUIRE(fields.size() == names.size());

        for (size_t i = 0u; i < fields.size(); ++i)
        {
            REQUIRE(fields[i].name == names[i]);
            REQUIRE(fields[i].type.kind == kinds[i]);
            REQUIRE((fields[i].type.enumType != nullptr) == (kinds[i] == FieldKind::Enum));
            REQUIRE((fields[i].type.structType != nullptr) == (kinds[i] == FieldKind::Struct));
        }

        REQUIRE(StructTypeOf<Lamp>.findField("cache") == nullptr);
        REQUIRE(StructTypeOf<Lamp>.findField("") == nullptr);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Field hints", "[core::reflection]")
    {
        auto const& intensity = StructTypeOf<Lamp>.findField("intensity")->hints;
        REQUIRE(intensity.min == 0.0f);
        REQUIRE(intensity.max == 100.0f);
        REQUIRE(intensity.unit == "cd");
        REQUIRE(!intensity.readOnly);
        REQUIRE(!intensity.notSaved);

        auto const& count = StructTypeOf<Lamp>.findField("count")->hints;
        REQUIRE(!count.min.has_value());
        REQUIRE(!count.max.has_value());
        REQUIRE(count.readOnly);
        REQUIRE(count.notSaved);
    } LITL_END_TEST_CASE

    namespace
    {
        /// <summary>
        /// Reads the value, writes another one, and checks that only this one member has changed.
        /// </summary>
        template<typename T>
        void requireReadWrite(std::string_view name, T Lamp::* member, T const& newValue)
        {
            Lamp lamp{};
            Field const* field = StructTypeOf<Lamp>.findField(name);

            INFO(name);
            REQUIRE(field != nullptr);
            REQUIRE(field->get<T>(&lamp) == lamp.*member);
            REQUIRE(!(lamp.*member == newValue));
            REQUIRE(field->set(&lamp, newValue));
            REQUIRE(lamp.*member == newValue);

            uint32_t changedCount = 0u;
            const Lamp original{};

            const auto countChange = [&](auto Lamp::* other) { changedCount += (lamp.*other == original.*other) ? 0u : 1u; };
            countChange(&Lamp::enabled); countChange(&Lamp::offset); countChange(&Lamp::count); countChange(&Lamp::intensity);
            countChange(&Lamp::size); countChange(&Lamp::position); countChange(&Lamp::plane); countChange(&Lamp::rotation);
            countChange(&Lamp::tint); countChange(&Lamp::shape); countChange(&Lamp::falloff); countChange(&Lamp::cache);
            REQUIRE(changedCount == 1u);
        }
    }

    LITL_TEST_CASE("Read and write every kind of field", "[core::reflection]")
    {
        requireReadWrite("enabled", &Lamp::enabled, false);
        requireReadWrite("offset", &Lamp::offset, 7);
        requireReadWrite("count", &Lamp::count, 9u);
        requireReadWrite("intensity", &Lamp::intensity, 8.5f);
        requireReadWrite("size", &Lamp::size, vec2{ 5.0f, 6.0f });
        requireReadWrite("position", &Lamp::position, vec3{ 5.0f, 6.0f, 7.0f });
        requireReadWrite("plane", &Lamp::plane, vec4{ 5.0f, 6.0f, 7.0f, 8.0f });
        requireReadWrite("rotation", &Lamp::rotation, quat::fromEuler(0.0f, 90.0f, 0.0f));
        requireReadWrite("tint", &Lamp::tint, color{ 0.5f, 0.6f, 0.7f, 0.8f });
        requireReadWrite("shape", &Lamp::shape, Shape::Squaer);
        requireReadWrite("falloff", &Lamp::falloff, Falloff{ 3.0f, 4.0f });
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Fields refuse other types", "[core::reflection]")
    {
        Lamp lamp{};
        Field const* intensity = StructTypeOf<Lamp>.findField("intensity");

        REQUIRE(intensity->is<float>());
        REQUIRE(!intensity->is<int32_t>());
        REQUIRE(!intensity->get<int32_t>(&lamp).has_value());
        REQUIRE(!intensity->set(&lamp, 7));
        REQUIRE(lamp.intensity == 5.0f);

        // Same size and layout, but not the same type
        REQUIRE(!StructTypeOf<Lamp>.findField("tint")->set(&lamp, vec4{ 1.0f, 1.0f, 1.0f, 1.0f }));
        REQUIRE(!StructTypeOf<Lamp>.findField("shape")->set(&lamp, uint8_t{ 1u }));
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Edit a field of a nested struct", "[core::reflection]")
    {
        Lamp lamp{};
        Field const* falloff = StructTypeOf<Lamp>.findField("falloff");
        Field const* end = falloff->type.structType->findField("end");
        REQUIRE(end != nullptr);

        float inspected = 0.0f;
        falloff->inspect(&lamp, [&](void const* value) { inspected = end->get<float>(value).value_or(-1.0f); });
        REQUIRE(inspected == 2.0f);

        // Without returning true the change is thrown away.
        falloff->edit(&lamp, [&](void* value) { end->set(value, 9.0f); return false; });
        REQUIRE(lamp.falloff == Falloff{ 1.0f, 2.0f });

        falloff->edit(&lamp, [&](void* value) { return end->set(value, 9.0f); });
        REQUIRE(lamp.falloff == Falloff{ 1.0f, 9.0f });
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Properties use the getter and setter", "[core::reflection]")
    {
        Versioned object{};
        const auto type = StructTypeOf<Versioned>;
        REQUIRE(type.fields.size() == 3u);
        REQUIRE(type.findField("scale")->hints.min == 0.0f);

        REQUIRE(type.findField("scale")->get<float>(&object) == 1.0f);
        REQUIRE(type.findField("position")->get<vec3>(&object) == vec3{ 0.0f, 0.0f, 0.0f });
        REQUIRE(object.getVersion() == 0u);

        REQUIRE(type.findField("scale")->set(&object, 3.0f));
        REQUIRE(object.getScale() == 3.0f);
        REQUIRE(object.getVersion() == 1u);

        REQUIRE(type.findField("position")->set(&object, vec3{ 1.0f, 2.0f, 3.0f }));
        REQUIRE(static_cast<Versioned const&>(object).getPosition() == vec3{ 1.0f, 2.0f, 3.0f });
        REQUIRE(object.getVersion() == 2u);

        // A nested struct also goes through the setter, but only if it has changed.
        Field const* falloff = type.findField("falloff");
        Field const* start = falloff->type.structType->findField("start");

        falloff->edit(&object, [&](void*) { return false; });
        REQUIRE(object.getVersion() == 2u);

        falloff->edit(&object, [&](void* value) { return start->set(value, 0.5f); });
        REQUIRE(object.getFalloff() == Falloff{ 0.5f, 2.0f });
        REQUIRE(object.getVersion() == 3u);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Keep the name of a renamed member", "[core::reflection]")
    {
        Renamed object{};
        const auto type = StructTypeOf<Renamed>;

        REQUIRE(type.fields.size() == 3u);
        REQUIRE(type.findField("newName") == nullptr);
        REQUIRE(type.findField("oldName")->hints.unit == "m");
        REQUIRE(type.findField("oldName")->set(&object, 5.0f));
        REQUIRE(object.newName == 5.0f);

        REQUIRE(type.findField("doubled")->get<float>(&object) == 4.0f);
        REQUIRE(type.findField("doubled")->set(&object, 6.0f));
        REQUIRE(object.other == 3.0f);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Enum names", "[core::reflection]")
    {
        REQUIRE(enumToName(Shape::Circle) == "Circle");
        REQUIRE(enumToName(Shape::Squaer) == "Square");
        REQUIRE(enumToName(static_cast<Shape>(77u)).empty());
        REQUIRE(enumFromName<Shape>("Square") == Shape::Squaer);
        REQUIRE(!enumFromName<Shape>("Squaer").has_value());
        REQUIRE(!enumFromName<Shape>("square").has_value());
        REQUIRE(!enumFromName<Shape>("").has_value());

        REQUIRE(enumToName(Signed::Negative) == "Negative");
        REQUIRE(enumFromName<Signed>("Negative") == Signed::Negative);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Enum field without knowing its type", "[core::reflection]")
    {
        Lamp lamp{};
        Field const* shape = StructTypeOf<Lamp>.findField("shape");
        EnumType const& enumType = *shape->type.enumType;

        REQUIRE(enumType.valueCount == 2u);
        REQUIRE(enumType.nameAt(0u) == "Circle");
        REQUIRE(enumType.nameAt(1u) == "Square");

        std::string_view name{};
        shape->inspect(&lamp, [&](void const* value) { name = enumType.toName(value); });
        REQUIRE(name == "Circle");

        shape->edit(&lamp, [&](void* value) { return enumType.fromName("Square", value); });
        REQUIRE(lamp.shape == Shape::Squaer);

        shape->edit(&lamp, [&](void* value) { return enumType.fromName("Triangle", value); });
        REQUIRE(lamp.shape == Shape::Squaer);
    } LITL_END_TEST_CASE
}
