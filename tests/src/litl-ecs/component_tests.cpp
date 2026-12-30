#include "tests.hpp"
#include "litl-core/hash.hpp"
#include "litl-core/containers/fixedSortedArray.hpp"
#include "litl-ecs/tests-common.hpp"
#include "litl-ecs/component/component.hpp"
#include "litl-ecs/component/componentData.hpp"
#include "litl-ecs/component/componentRegistry.hpp"

namespace litl::tests::RegisterComponentsTest
{
    // Not used by anything else, as using a component also registers it.
    struct First { uint32_t a{ 0u }; };
    struct Second { uint32_t b{ 0u }; };
}

LITL_REGISTER_TYPE_NAME(litl::tests::RegisterComponentsTest::First)
LITL_REGISTER_TYPE_NAME(litl::tests::RegisterComponentsTest::Second)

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
            [](void*) {}, [](void*, void*) {}, [](void*) {});

        REQUIRE(otherModuleDescriptor == fooDescriptor);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("ComponentRegistry reports conflicting components", "[ecs::component]")
    {
        auto fooDescriptor = ComponentDescriptor::get<Foo>();

        const auto registerAsFoo = [](TypeId typeId, size_t size, size_t alignment)
            {
                return ComponentRegistry::findOrCreate(type_name<Foo>(), typeId, size, alignment, [](void*) {}, [](void*, void*) {}, [](void*) {});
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