#include "tests.hpp"
#include <cstdint>
#include <string>

#include "litl-core/containers/concurrentSingleQueue.hpp"

namespace litl::tests
{
    LITL_TEST_CASE("Push-Pop Single-Threaded", "[core::containers::concurrentSingleQueue]")
    {
        ConcurrentSingleQueue<uint32_t> queue{ 5 };

        REQUIRE(queue.size() == 0);
        REQUIRE(queue.capacity() == 5);
        REQUIRE(queue.enqueue(1) == true);
        REQUIRE(queue.enqueue(2) == true);
        REQUIRE(queue.enqueue(3) == true);
        REQUIRE(queue.enqueue(4) == true);
        REQUIRE(queue.enqueue(5) == true);
        REQUIRE(queue.enqueue(6) == false);
        REQUIRE(queue.empty() == false);
        REQUIRE(queue.full() == true);
        REQUIRE(queue.size() == 5);
        REQUIRE(queue.dequeue() == 1);
        REQUIRE(queue.full() == false);
        REQUIRE(queue.dequeue() == 2);
        REQUIRE(queue.dequeue() == 3);
        REQUIRE(queue.dequeue() == 4);
        REQUIRE(queue.dequeue() == 5);
        REQUIRE(queue.dequeue() == std::nullopt);
        REQUIRE(queue.size() == 0);
        REQUIRE(queue.empty() == true);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Push-Peek Single-Threaded", "[core::containers::concurrentSingleQueue]")
    {
        ConcurrentSingleQueue<uint32_t> queue{ 5 };

        REQUIRE(queue.size() == 0);
        REQUIRE(queue.peek() == std::nullopt);

        queue.enqueue(55);

        REQUIRE(queue.size() == 1);
        REQUIRE(queue.peek() == 55);
        REQUIRE(queue.size() == 1);
        REQUIRE(queue.dequeue() == 55);
        REQUIRE(queue.peek() == std::nullopt);
        REQUIRE(queue.size() == 0);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Peek Leaves The Item", "[core::containers::concurrentSingleQueue]")
    {
        const std::string text = "long enough to be allocated on the heap, so that a move would empty it";
        ConcurrentSingleQueue<std::string> queue{ 5 };

        REQUIRE(queue.enqueue(text) == true);
        REQUIRE(queue.peek() == text);
        REQUIRE(queue.peek() == text);
        REQUIRE(queue.dequeue() == text);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Size After Wrapping Around", "[core::containers::concurrentSingleQueue]")
    {
        constexpr uint32_t Capacity = 3u;
        ConcurrentSingleQueue<uint32_t> queue{ Capacity };

        // One more slot than the capacity, so this starts at every position in the buffer.
        for (uint32_t start = 0u; start <= Capacity; ++start)
        {
            for (uint32_t i = 0u; i < Capacity; ++i)
            {
                REQUIRE(queue.size() == i);
                REQUIRE(queue.full() == false);
                REQUIRE(queue.enqueue(i) == true);
            }

            REQUIRE(queue.size() == Capacity);
            REQUIRE(queue.full() == true);
            REQUIRE(queue.enqueue(99u) == false);

            for (uint32_t i = 0u; i < Capacity; ++i)
            {
                REQUIRE(queue.dequeue() == i);
            }

            REQUIRE(queue.empty() == true);

            // Move the start of the next round along by one slot.
            REQUIRE(queue.enqueue(0u) == true);
            REQUIRE(queue.dequeue() == 0u);
        }
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Push-Clear Single-Threaded", "[core::containers::concurrentSingleQueue]")
    {
        ConcurrentSingleQueue<uint32_t> queue{ 50 };

        for (int i = 0; i < 50; ++i)
        {
            queue.enqueue(i);
        }

        REQUIRE(queue.size() == 50);
        REQUIRE(queue.peek() == 0);     // queue is FIFO

        queue.clear();

        REQUIRE(queue.size() == 0);
        REQUIRE(queue.peek() == std::nullopt);
    } LITL_END_TEST_CASE
}