#include <string>
#include <type_traits>

#include "tests.hpp"
#include "litl-core/shortText.hpp"

namespace litl::tests
{
    LITL_TEST_CASE("ShortText keeps text that fits", "[core::shortText]")
    {
        static_assert(std::is_standard_layout_v<ShortText> && std::is_trivially_copyable_v<ShortText>);
        static_assert(ShortText{ "Floor" }.view() == "Floor");
        static_assert(ShortText{}.empty());

        const std::string longest(ShortText::MaxLength, 'x');
        REQUIRE(ShortText::fits(longest));
        REQUIRE(ShortText{ longest }.view() == longest);
        REQUIRE(ShortText{ "" }.empty());

        // What a longer text leaves behind does not matter when comparing.
        ShortText text{ longest };
        text = "a";
        REQUIRE(text == ShortText{ "a" });
        REQUIRE(text != ShortText{ "b" });
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("ShortText cuts off text that is too long", "[core::shortText]")
    {
        const std::string longest(ShortText::MaxLength, 'x');
        REQUIRE_FALSE(ShortText::fits(longest + "y"));
        REQUIRE(ShortText{ longest + "y" }.view() == longest);

        // Characters of 2 and 4 bytes are left out if they do not fit completely.
        const std::string start(ShortText::MaxLength - 1u, 'x');
        REQUIRE(ShortText{ start + "\xC3\xA9" }.view() == start);
        REQUIRE(ShortText{ start + "\xF0\x9F\x98\x80" }.view() == start);
        REQUIRE(ShortText{ start.substr(1u) + "\xC3\xA9" }.view() == start.substr(1u) + "\xC3\xA9");

        // Text ends at the first 0
        REQUIRE_FALSE(ShortText::fits(std::string_view{ "a\0b", 3u }));
        REQUIRE(ShortText{ std::string_view{ "a\0b", 3u } } == ShortText{ "a" });
    } LITL_END_TEST_CASE
}
