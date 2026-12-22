#include <vector>

#include <catch2/catch_approx.hpp>

#include "tests.hpp"
#include "litl-renderer/gpuTimestampScopes.hpp"

namespace litl::tests
{
    LITL_TEST_CASE("Query Indices", "[renderer::gpuTimestampScopes]")
    {
        GpuTimestampScopes scopes;
        scopes.setup(4u);

        REQUIRE(scopes.queryCapacity() == 8u);

        REQUIRE(scopes.begin("A") == 0u);
        REQUIRE(scopes.end() == 1u);
        REQUIRE(scopes.begin("B") == 2u);
        REQUIRE(scopes.end() == 3u);

        REQUIRE(scopes.scopeCount() == 2u);
        REQUIRE(scopes.queryCount() == 4u);
        REQUIRE(scopes.openCount() == 0u);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Nesting", "[renderer::gpuTimestampScopes]")
    {
        GpuTimestampScopes scopes;
        scopes.setup(4u);

        REQUIRE(scopes.begin("Frame") == 0u);           // scope 0
        REQUIRE(scopes.begin("Pass") == 2u);            // scope 1, inside Frame
        REQUIRE(scopes.openCount() == 2u);
        REQUIRE(scopes.end() == 3u);                    // closes Pass, the innermost
        REQUIRE(scopes.end() == 1u);                    // closes Frame

        const std::vector<uint64_t> timestamps{ 100u, 500u, 200u, 300u };
        std::vector<GpuScopeTiming> timings;
        scopes.resolve(timestamps, 1.0, 64u, timings);

        REQUIRE(timings.size() == 2u);
        REQUIRE(timings[0].name == "Frame");
        REQUIRE(timings[0].depth == 0u);
        REQUIRE(timings[1].name == "Pass");
        REQUIRE(timings[1].depth == 1u);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Resolve Converts Ticks To Milliseconds", "[renderer::gpuTimestampScopes]")
    {
        GpuTimestampScopes scopes;
        scopes.setup(2u);

        (void)scopes.begin("A");
        (void)scopes.end();

        // 2,000,000 ticks at 0.5 ns per tick = 1 ms.
        const std::vector<uint64_t> timestamps{ 1'000'000u, 3'000'000u };
        std::vector<GpuScopeTiming> timings;
        scopes.resolve(timestamps, 0.5, 64u, timings);

        REQUIRE(timings.size() == 1u);
        REQUIRE(timings[0].milliseconds == Catch::Approx(1.0));
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Resolve Handles Wrap Around", "[renderer::gpuTimestampScopes]")
    {
        GpuTimestampScopes scopes;
        scopes.setup(1u);

        (void)scopes.begin("A");
        (void)scopes.end();

        // A 36-bit counter that wrapped between begin and end: (0x10 - 0xFFFFFFFF0) mod 2^36 = 0x20 ticks.
        const std::vector<uint64_t> timestamps{ 0xFFFFFFFF0ull, 0x10ull };
        std::vector<GpuScopeTiming> timings;
        scopes.resolve(timestamps, 1'000'000.0, 36u, timings);        // 1 ms per tick to keep the numbers readable

        REQUIRE(timings.size() == 1u);
        REQUIRE(timings[0].milliseconds == Catch::Approx(32.0));
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Resolve Skips Incomplete Scopes", "[renderer::gpuTimestampScopes]")
    {
        GpuTimestampScopes scopes;
        scopes.setup(4u);

        (void)scopes.begin("Unavailable");
        (void)scopes.end();
        (void)scopes.begin("Complete");
        (void)scopes.end();
        (void)scopes.begin("NeverClosed");

        const std::vector<uint64_t> timestamps{ GpuTimestampScopes::UnavailableTimestamp, 10u, 20u, 30u, 40u, 50u };
        std::vector<GpuScopeTiming> timings;
        scopes.resolve(timestamps, 1.0, 64u, timings);

        REQUIRE(timings.size() == 1u);
        REQUIRE(timings[0].name == "Complete");
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Capacity Drops Scopes But Keeps Balance", "[renderer::gpuTimestampScopes]")
    {
        GpuTimestampScopes scopes;
        scopes.setup(1u);

        REQUIRE(scopes.begin("Frame") == 0u);
        REQUIRE(!scopes.begin("Dropped").has_value());
        REQUIRE(scopes.droppedCount() == 1u);

        REQUIRE(!scopes.end().has_value());             // closes the dropped scope
        REQUIRE(scopes.end() == 1u);                    // still closes Frame, not something else

        REQUIRE(scopes.scopeCount() == 1u);
        REQUIRE(scopes.openCount() == 0u);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Unmatched End", "[renderer::gpuTimestampScopes]")
    {
        GpuTimestampScopes scopes;
        scopes.setup(2u);

        REQUIRE(!scopes.end().has_value());
        REQUIRE(scopes.begin("A") == 0u);               // still starts from the first scope
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Clear", "[renderer::gpuTimestampScopes]")
    {
        GpuTimestampScopes scopes;
        scopes.setup(1u);

        (void)scopes.begin("A");
        (void)scopes.begin("Dropped");
        scopes.clear();

        REQUIRE(scopes.scopeCount() == 0u);
        REQUIRE(scopes.openCount() == 0u);
        REQUIRE(scopes.droppedCount() == 0u);
        REQUIRE(scopes.queryCapacity() == 2u);
        REQUIRE(scopes.begin("B") == 0u);
    } LITL_END_TEST_CASE
}
