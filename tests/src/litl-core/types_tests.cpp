#include "tests.hpp"
#include "litl-core/types.hpp"

namespace litl::tests
{
    struct Foo
    {

    };

    struct Bar
    {

    };
}

LITL_REGISTER_TYPE_NAME(litl::tests::Foo)
LITL_REGISTER_TYPE_NAME(litl::tests::Bar)

namespace litl::tests
{
    LITL_TEST_CASE("Type IDs", "[core::types]")
    {
        const auto fooId = type_id<Foo>();
        const auto barId = type_id<Bar>();

        REQUIRE(type_id<Foo>() == fooId);
        REQUIRE(type_id<Bar>() == barId);
        REQUIRE(fooId != barId);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Type IDs are shared between modules", "[core::types]")
    {
        // Another module (DLL) has its own copy of type_id, but asks with the same key.
        REQUIRE(find_or_create_type_id__(type_key__<Foo>()) == type_id<Foo>());
        REQUIRE(find_or_create_type_id__(type_key__<Bar>()) == type_id<Bar>());

        STATIC_REQUIRE(type_key__<Foo>() != type_key__<Bar>());
        STATIC_REQUIRE(type_key__<Foo>() != type_key__<Foo const>());
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Type Names", "[core::types]")
    {
        const auto expectedFooName = "litl::tests::Foo";
        const auto expectedBarName = "litl::tests::Bar";

        const auto fooName = type_name<Foo>();
        const auto barName = type_name<Bar>();

        REQUIRE(type_name<Foo>() == expectedFooName);
        REQUIRE(type_name<Foo>() == fooName);

        REQUIRE(type_name<Bar>() == expectedBarName);
        REQUIRE(type_name<Bar>() == barName);
    } LITL_END_TEST_CASE
}