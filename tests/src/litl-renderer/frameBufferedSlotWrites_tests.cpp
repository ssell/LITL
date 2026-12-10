#include <utility>
#include <vector>

#include "tests.hpp"
#include "litl-renderer/frameBufferedSlotWrites.hpp"

namespace litl::tests
{
    namespace
    {
        using Writes = std::vector<std::pair<uint32_t, uint32_t>>;

        [[nodiscard]] Writes drain(FrameBufferedSlotWrites<uint32_t>& queue, uint32_t setIndex)
        {
            Writes writes;
            queue.drain(setIndex, [&](uint32_t slot, uint32_t const& value) { writes.emplace_back(slot, value); });
            return writes;
        }
    }

    LITL_TEST_CASE("Setup", "[renderer::frameBufferedSlotWrites]")
    {
        FrameBufferedSlotWrites<uint32_t> queue;
        queue.setup(3u, 16u);

        REQUIRE(queue.setCount() == 3u);
        REQUIRE(queue.slotCapacity() == 16u);

        for (uint32_t set = 0u; set < 3u; ++set)
        {
            REQUIRE(queue.pendingCount(set) == 0u);
            REQUIRE(drain(queue, set).empty());
        }
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Write Reaches Every Set Once", "[renderer::frameBufferedSlotWrites]")
    {
        FrameBufferedSlotWrites<uint32_t> queue;
        queue.setup(3u, 16u);
        queue.queue(4u, 100u);

        for (uint32_t set = 0u; set < 3u; ++set)
        {
            REQUIRE(queue.pendingCount(set) == 1u);
            REQUIRE(drain(queue, set) == Writes{ { 4u, 100u } });
            REQUIRE(queue.pendingCount(set) == 0u);
            REQUIRE(drain(queue, set).empty());          // Drained sets stay empty until something new is queued
        }
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Last Write Wins", "[renderer::frameBufferedSlotWrites]")
    {
        FrameBufferedSlotWrites<uint32_t> queue;
        queue.setup(2u, 16u);
        queue.queue(4u, 100u);
        queue.queue(4u, 200u);
        queue.queue(4u, 300u);

        REQUIRE(queue.pendingCount(0u) == 1u);
        REQUIRE(drain(queue, 0u) == Writes{ { 4u, 300u } });
        REQUIRE(drain(queue, 1u) == Writes{ { 4u, 300u } });
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Drain Order Is First Queued", "[renderer::frameBufferedSlotWrites]")
    {
        FrameBufferedSlotWrites<uint32_t> queue;
        queue.setup(1u, 16u);
        queue.queue(9u, 1u);
        queue.queue(2u, 2u);
        queue.queue(9u, 3u);        // Rewrite keeps its original position
        queue.queue(5u, 4u);

        REQUIRE(drain(queue, 0u) == Writes{ { 9u, 3u }, { 2u, 2u }, { 5u, 4u } });
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Sets Drain Independently", "[renderer::frameBufferedSlotWrites]")
    {
        FrameBufferedSlotWrites<uint32_t> queue;
        queue.setup(2u, 16u);

        queue.queue(1u, 10u);
        REQUIRE(drain(queue, 0u) == Writes{ { 1u, 10u } });

        queue.queue(2u, 20u);

        // Set 0 only sees the new write. Set 1 has not drained yet and sees both.
        REQUIRE(drain(queue, 0u) == Writes{ { 2u, 20u } });
        REQUIRE(drain(queue, 1u) == Writes{ { 1u, 10u }, { 2u, 20u } });
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Release Then Reacquire", "[renderer::frameBufferedSlotWrites]")
    {
        // Mirrors the texture table: slot 7 holds texture A, is released (fallback 0), then immediately reused by texture B.
        constexpr uint32_t Fallback = 0u;
        constexpr uint32_t TextureA = 1u;
        constexpr uint32_t TextureB = 2u;

        FrameBufferedSlotWrites<uint32_t> queue;
        queue.setup(3u, 16u);

        queue.queue(7u, TextureA);

        for (uint32_t set = 0u; set < 3u; ++set)
        {
            REQUIRE(drain(queue, set) == Writes{ { 7u, TextureA } });
        }

        queue.queue(7u, Fallback);
        REQUIRE(drain(queue, 0u) == Writes{ { 7u, Fallback } });      // Set 0 reached its safe point between the release and the reuse

        queue.queue(7u, TextureB);

        REQUIRE(drain(queue, 0u) == Writes{ { 7u, TextureB } });      // Already saw the fallback, now gets B
        REQUIRE(drain(queue, 1u) == Writes{ { 7u, TextureB } });      // Never saw the fallback; B replaces it
        REQUIRE(drain(queue, 2u) == Writes{ { 7u, TextureB } });
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Clear", "[renderer::frameBufferedSlotWrites]")
    {
        FrameBufferedSlotWrites<uint32_t> queue;
        queue.setup(2u, 16u);
        queue.queue(3u, 1u);
        queue.clear();

        REQUIRE(queue.setCount() == 0u);
        REQUIRE(queue.slotCapacity() == 0u);
        REQUIRE(queue.pendingCount(0u) == 0u);
    } LITL_END_TEST_CASE
}
