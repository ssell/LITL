#include "tests.hpp"
#include "litl-core/hash.hpp"
#include "litl-core/containers/fixedSortedArray.hpp"
#include "litl-core/reflection.hpp"
#include "litl-ecs/tests-common.hpp"
#include "litl-ecs/archetype/archetypeRegistry.hpp"
#include "litl-ecs/component/component.hpp"
#include "litl-ecs/component/componentData.hpp"
#include "litl-ecs/component/componentRegistry.hpp"

namespace litl::tests::RegisterComponentsTest
{
    // Not used by anything else, as using a component also registers it.
    struct First { uint32_t a{ 0u }; };
    struct Second { uint32_t b{ 0u }; };
}

namespace litl::tests::DescribedComponentTest
{
    struct Lamp
    {
        float intensity{ 5.0f };
        uint32_t count{ 2u };
    };
}

LITL_DESCRIBE(litl::tests::DescribedComponentTest::Lamp,
    LITL_FIELD(intensity, { .min = 0.0f }),
    LITL_FIELD(count));

LITL_REGISTER_COMPONENT(litl::tests::DescribedComponentTest::Lamp)

LITL_REGISTER_COMPONENT(litl::tests::RegisterComponentsTest::First)
LITL_REGISTER_COMPONENT(litl::tests::RegisterComponentsTest::Second)

namespace litl::tests
{
    LITL_TEST_CASE("Component Descriptor", "[ecs::component]")
    {
        auto fooDescriptor0 = ComponentDescriptor::get<Foo>();
        auto fooDescriptor1 = ComponentDescriptor::get<Foo>();
        auto barDescriptor0 = ComponentDescriptor::get<Bar>();
        auto barDescriptor1 = ComponentDescriptor::get<Bar>();

        REQUIRE(fooDescriptor0 == fooDescriptor1);
        REQUIRE(fooDescriptor0 != barDescriptor0);
        REQUIRE(barDescriptor0 == barDescriptor1);

        REQUIRE(fooDescriptor0->id == fooDescriptor1->id);
        REQUIRE(fooDescriptor0->id != barDescriptor0->id);
        REQUIRE(barDescriptor0->id == barDescriptor1->id);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("ComponentTypeId", "[ecs::component]")
    {
        auto fooDescriptor = ComponentDescriptor::get<Foo>();
        auto barDescriptor = ComponentDescriptor::get<Bar>();

        REQUIRE(getComponentTypeId<Foo>() == fooDescriptor->id);
        REQUIRE(getComponentTypeId<Bar>() == barDescriptor->id);
        REQUIRE(getComponentTypeId<Foo>() != getComponentTypeId<Bar>());
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("StableComponentTypeId", "[ecs::component]")
    {
        auto fooDescriptor = ComponentDescriptor::get<Foo>();
        auto barDescriptor = ComponentDescriptor::get<Bar>();

        const auto expectedFooStableId = litl::hashString("litl::tests::Foo");
        const auto expectedBarStableId = litl::hashString("litl::tests::Bar");

        REQUIRE(fooDescriptor->stableId == expectedFooStableId);
        REQUIRE(getStableComponentTypeId<Foo>() == fooDescriptor->stableId);

        REQUIRE(barDescriptor->stableId == expectedBarStableId);
        REQUIRE(getStableComponentTypeId<Bar>() == barDescriptor->stableId);

        REQUIRE(getStableComponentTypeId<Foo>() != getStableComponentTypeId<Bar>());
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("ComponentRegistry Tracking", "[ecs::component]")
    {
        auto fooDescriptor = ComponentDescriptor::get<Foo>();
        auto barDescriptor = ComponentDescriptor::get<Bar>();

        REQUIRE(ComponentRegistry::find(fooDescriptor->id) == fooDescriptor);
        REQUIRE(ComponentRegistry::findByStableId(fooDescriptor->stableId) == fooDescriptor);

        REQUIRE(ComponentRegistry::find(barDescriptor->id) == barDescriptor);
        REQUIRE(ComponentRegistry::findByStableId(barDescriptor->stableId) == barDescriptor);
    } LITL_END_TEST_CASE

    // Another module (DLL) asks for a component with its own copy of the template, and so its own functions.
    LITL_TEST_CASE("ComponentRegistry shares descriptors between modules", "[ecs::component]")
    {
        auto fooDescriptor = ComponentDescriptor::get<Foo>();

        auto otherModuleDescriptor = ComponentRegistry::findOrCreate(type_name<Foo>(), type_id<Foo>(), sizeof(Foo), alignof(Foo),
            [](void*) {}, [](void*, void*) {}, [](void*) {}, nullptr);

        REQUIRE(otherModuleDescriptor == fooDescriptor);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("ComponentRegistry reports conflicting components", "[ecs::component]")
    {
        auto fooDescriptor = ComponentDescriptor::get<Foo>();

        const auto registerAsFoo = [](TypeId typeId, size_t size, size_t alignment)
            {
                return ComponentRegistry::findOrCreate(type_name<Foo>(), typeId, size, alignment, [](void*) {}, [](void*, void*) {}, [](void*) {}, nullptr);
            };

        // A different type with the same name
        LITL_START_ASSERT_CAPTURE
            registerAsFoo(type_id<Bar>(), sizeof(Foo), alignof(Foo));
        LITL_END_ASSERT_CAPTURE

        // The same type with another layout, such as from a module that was not rebuilt
        LITL_START_ASSERT_CAPTURE
            registerAsFoo(type_id<Foo>(), sizeof(Foo) * 2, alignof(Foo));
        LITL_END_ASSERT_CAPTURE

        LITL_START_ASSERT_CAPTURE
            registerAsFoo(type_id<Foo>(), sizeof(Foo), alignof(Foo) * 2);
        LITL_END_ASSERT_CAPTURE

        // The original is left as it was
        REQUIRE(ComponentRegistry::findByStableId(fooDescriptor->stableId) == fooDescriptor);
        REQUIRE(fooDescriptor->size == sizeof(Foo));
        REQUIRE(fooDescriptor->alignment == alignof(Foo));
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Register components", "[ecs::component]")
    {
        const auto firstId = ComponentDescriptor::getStableId<RegisterComponentsTest::First>();
        const auto secondId = ComponentDescriptor::getStableId<RegisterComponentsTest::Second>();

        REQUIRE(ComponentRegistry::findByStableId(firstId) == nullptr);
        REQUIRE(ComponentRegistry::findByStableId(secondId) == nullptr);

        registerComponents<RegisterComponentsTest::First, RegisterComponentsTest::Second>();

        REQUIRE(ComponentRegistry::findByStableId(firstId) != nullptr);
        REQUIRE(ComponentRegistry::findByStableId(secondId) != nullptr);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Component name and fields", "[ecs::component]")
    {
        using DescribedComponentTest::Lamp;

        // Also in Release
        REQUIRE(ComponentDescriptor::get<Lamp>()->name == "litl::tests::DescribedComponentTest::Lamp");
        REQUIRE(ComponentDescriptor::get<Lamp>()->structType == &StructTypeOf<Lamp>);

        REQUIRE(ComponentDescriptor::get<Foo>()->name == "litl::tests::Foo");
        REQUIRE(ComponentDescriptor::get<Foo>()->structType == nullptr);

        REQUIRE(ComponentDescriptor::find("litl::tests::Foo") == ComponentDescriptor::get<Foo>());
        REQUIRE(ComponentDescriptor::find("litl::tests::foo") == nullptr);
        REQUIRE(ComponentDescriptor::find("") == nullptr);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Edit a component without knowing its type", "[ecs::component]")
    {
        using DescribedComponentTest::Lamp;

        // More than fit in one chunk, and next to another component.
        constexpr uint32_t entityCount = 3000u;
        World world{};
        std::vector<Entity> entities{};

        for (uint32_t i = 0u; i < entityCount; ++i)
        {
            entities.push_back(world.createImmediate());
            world.addComponentImmediate(entities[i], Bar{ 1.0f, i });
            world.addComponentImmediate(entities[i], Lamp{ 5.0f, i });
        }

        REQUIRE(ArchetypeRegistry::get<Bar, Lamp>()->chunkCount() > 1u);

        auto const* descriptor = ComponentDescriptor::find("litl::tests::DescribedComponentTest::Lamp");
        REQUIRE(descriptor != nullptr);

        auto const* intensity = descriptor->structType->findField("intensity");
        auto const* count = descriptor->structType->findField("count");
        bool allFound = true;

        for (uint32_t i = 0u; i < entityCount; ++i)
        {
            void* component = world.getRawComponent(entities[i], descriptor->id);
            allFound = allFound && (component != nullptr) && (count->get<uint32_t>(component) == i) && intensity->set(component, static_cast<float>(i) * 0.5f);
        }

        REQUIRE(allFound);

        bool allChanged = true;

        for (uint32_t i = 0u; i < entityCount; ++i)
        {
            const auto lamp = world.getComponent<Lamp>(entities[i]);
            const auto bar = world.getComponent<Bar>(entities[i]);
            allChanged = allChanged && lamp.has_value() && (lamp->intensity == static_cast<float>(i) * 0.5f) && (lamp->count == i);
            allChanged = allChanged && bar.has_value() && (bar->a == 1.0f) && (bar->b == i);
        }

        REQUIRE(allChanged);

        // Not on the entity, or no entity at all
        REQUIRE(world.getRawComponent(entities[0], getComponentTypeId<Foo>()) == nullptr);
        REQUIRE(world.getRawComponent(Entity{}, descriptor->id) == nullptr);

        const Entity destroyed = entities[0];

        for (auto entity : entities)
        {
            world.destroyImmediate(entity);
        }

        REQUIRE(world.getRawComponent(destroyed, descriptor->id) == nullptr);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("ComponentRegistry find unknown", "[ecs::component]")
    {
        REQUIRE(ComponentRegistry::findByStableId(ComponentDescriptor::getStableId("litl::tests::NotAComponent")) == nullptr);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("ComponentData Sort", "[ecs::componentData]")
    {
        const auto fooId = getComponentTypeId<Foo>();
        const auto barId = getComponentTypeId<Bar>();
        const auto bazId = getComponentTypeId<Baz>();

        // FixedSortedArray is a crucial part of World::mutate
        FixedSortedArray<ComponentData> components({
            ComponentData{ bazId, nullptr },
            ComponentData{ fooId, nullptr },
            ComponentData{ barId, nullptr },
            ComponentData{ fooId, nullptr },
            ComponentData{ barId, nullptr },
            ComponentData{ barId, nullptr }
        });

        // Do not know the sorting at compile time as it can be influenced by other tests
        // since component id is given on a first-come first-serve basis.
        std::array<ComponentTypeId, 3> expectedResult = { fooId, barId, bazId };
        std::sort(expectedResult.begin(), expectedResult.end());

        REQUIRE(components.size() == 3);
        REQUIRE((components.begin() + 0)->type == expectedResult[0]);
        REQUIRE((components.begin() + 1)->type == expectedResult[1]);
        REQUIRE((components.begin() + 2)->type == expectedResult[2]);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("ComponentTypeId Conversion", "[ecs::componentData]")
    {
        const auto fooId = getComponentTypeId<Foo>();
        const auto barId = getComponentTypeId<Bar>();
        const auto bazId = getComponentTypeId<Baz>();

        ComponentData fooData{ fooId, nullptr };
        ComponentData barData{ barId, nullptr };
        ComponentData bazData{ bazId, nullptr };

        ComponentTypeId foo = fooData;
        ComponentTypeId bar = barData;
        ComponentTypeId baz = bazData;

        REQUIRE(foo == fooId);
        REQUIRE(bar == barId);
        REQUIRE(baz == bazId);
    } LITL_END_TEST_CASE
}