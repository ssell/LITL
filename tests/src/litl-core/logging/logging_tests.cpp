#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>
#include "tests.hpp"
#include <catch2/generators/catch_generators.hpp>

#include "litl-core/logging/sinks/loggingSink.hpp"

namespace litl::tests
{
    /// <summary>
    /// The messages captured by a TestLoggingSink. Separate from the sink, as the logger deletes the sink on shutdown.
    /// </summary>
    class CapturedMessages
    {
    public:

        void add(std::string const& message)
        {
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                m_messages.push_back(message);
            }

            m_condition.notify_all();
        }

        /// <summary>
        /// Waits until (at least) the expected number of messages have arrived and returns all of them.
        /// The timeout is only there so that a lost message fails the test instead of hanging it.
        /// </summary>
        std::vector<std::string> waitFor(size_t count)
        {
            waitForCount(count);
            return get();
        }

        /// <summary>
        /// Same as waitFor, but only returns whether the messages arrived in time.
        /// </summary>
        bool waitForCount(size_t count)
        {
            std::unique_lock<std::mutex> lock(m_mutex);
            return m_condition.wait_for(lock, std::chrono::seconds(10), [&]() -> bool { return m_messages.size() >= count; });
        }

        std::vector<std::string> get()
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            return m_messages;
        }

    private:

        std::mutex m_mutex;
        std::condition_variable m_condition;
        std::vector<std::string> m_messages;
    };

    /// <summary>
    /// Supply our own test sink to capture the logged messages.
    /// </summary>
    class TestLoggingSink : public LoggingSink
    {
    public:

        explicit TestLoggingSink(std::shared_ptr<CapturedMessages> captured, std::chrono::milliseconds initialDelay = {})
            : m_captured(std::move(captured)), m_initialDelay(initialDelay)
        {

        }

    protected:

        void processMessage(std::string const& message) override
        {
            // Only sleeps for the first message (if at all), so that the others pile up in the queue.
            std::this_thread::sleep_for(std::exchange(m_initialDelay, {}));

            m_captured->add(message);
        }

    private:

        std::shared_ptr<CapturedMessages> m_captured;
        std::chrono::milliseconds m_initialDelay;
    };

    /// <summary>
    /// Handles initializing the logger for the tests.
    /// </summary>
    class LoggingWrapper
    {
    public:

        LoggingWrapper()
            : captured(std::make_shared<CapturedMessages>())
        {
            Logger::shutdown();                             // Start without the console sink used by the other tests.
            Logger::initialize("test", false, false);
            Logger::addSink(new TestLoggingSink(captured));
        }

        ~LoggingWrapper()
        {
            Logger::shutdown();
        }

        std::shared_ptr<CapturedMessages> captured;
    };

    LITL_TEST_CASE_METHOD(LoggingWrapper, "Basic Log Message", "[core::logging]")
    {
        const auto parameters = GENERATE(
            std::make_tuple<LogLevel, std::string>(LogLevel::Info, "Hello, World!"),
            std::make_tuple<LogLevel, std::string>(LogLevel::Error, "Hello, Error!")
        );

        Logger::log(std::get<LogLevel>(parameters), std::get<std::string>(parameters));

        const auto messages = captured->waitFor(1);

        REQUIRE(messages.size() == 1);
        REQUIRE(messages[0].contains(std::get<std::string>(parameters)));
    } LITL_END_TEST_CASE

    LITL_TEST_CASE_METHOD(LoggingWrapper, "Preserve Order", "[core::logging]")
    {
        const std::array<std::string, 4> parts = {
            "Hello, ",
            "World! ",
            "This is ",
            "a test."
        };

        for (const auto& part : parts)
        {
            Logger::info(part);
        }

        const auto messages = captured->waitFor(parts.size());

        REQUIRE(messages.size() == parts.size());

        for (size_t i = 0; i < parts.size(); ++i)
        {
            REQUIRE(messages[i].contains(parts[i]));
        }
    } LITL_END_TEST_CASE

    namespace
    {
        void logMany(uint32_t logAmount, std::string_view logMessage)
        {
            for (auto i = 0u; i < logAmount; ++i)
            {
                Logger::info(logMessage, " ", i, ";");
            }
        }
    }

    LITL_TEST_CASE_METHOD(LoggingWrapper, "Multithreaded Logging", "[core::logging]")
    {
        constexpr auto messagesPerThread = 1000u;

        {
            std::jthread thread0(logMany, messagesPerThread, "Thread0");
            std::jthread thread1(logMany, messagesPerThread, "Thread1");
            std::jthread thread2(logMany, messagesPerThread, "Thread2");
        }

        const auto messages = captured->waitFor(messagesPerThread * 3u);

        REQUIRE(messages.size() == messagesPerThread * 3u);

        // The threads may be interleaved, but the messages of each one have to be in order.
        std::array<uint32_t, 3> nextIndex{};

        for (auto const& message : messages)
        {
            for (auto t = 0u; t < 3u; ++t)
            {
                if (message.contains("Thread" + std::to_string(t)))
                {
                    REQUIRE(message.contains(" " + std::to_string(nextIndex[t]) + ";"));
                    nextIndex[t]++;
                }
            }
        }

        REQUIRE(nextIndex == std::array<uint32_t, 3>{ messagesPerThread, messagesPerThread, messagesPerThread });
    } LITL_END_TEST_CASE

    namespace
    {
        class CountingSink : public LoggingSink
        {
        public:

            std::atomic<uint32_t> count{ 0u };

        protected:

            void processMessage(std::string const&) override
            {
                count.fetch_add(1u);
            }
        };
    }

    LITL_TEST_CASE("Single Messages Are Not Delayed", "[core::logging]")
    {
        // A message that arrived just as the sink was about to wait used to stay in the queue until the next message.
        // So send each message right after the previous one was processed. This has to spin, as sleeping would miss that moment.

        CountingSink sink;
        uint32_t delayed = 0u;

        for (auto i = 0u; i < 100000u && delayed == 0u; ++i)
        {
            sink.enqueue("message");

            const auto start = std::chrono::steady_clock::now();

            while (sink.count.load() <= i)
            {
                if ((std::chrono::steady_clock::now() - start) > std::chrono::seconds(5))
                {
                    delayed++;
                    break;
                }
            }
        }

        sink.stop();

        REQUIRE(delayed == 0u);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE_METHOD(LoggingWrapper, "Shutdown Finishes Remaining Messages", "[core::logging]")
    {
        // A slow sink falls far behind, but still has to receive everything. Also makes sure that shutdown itself does not hang.
        auto slow = std::make_shared<CapturedMessages>();
        Logger::addSink(new TestLoggingSink(slow, std::chrono::milliseconds(100)));

        logMany(200u, "Message");
        Logger::shutdown();

        REQUIRE(captured->get().size() == 200u);
        REQUIRE(slow->get().size() == 200u);

        // Not running, so this should be ignored.
        Logger::info("Too late");
        REQUIRE(captured->get().size() == 200u);

        // It can be started again.
        Logger::initialize("test", false, false);
        Logger::addSink(new TestLoggingSink(captured));
        Logger::info("Restarted");

        const auto messages = captured->waitFor(201u);

        REQUIRE(messages.size() == 201u);
        REQUIRE(messages.back().contains("Restarted"));
    } LITL_END_TEST_CASE

    LITL_TEST_CASE_METHOD(LoggingWrapper, "Shutdown While Logging", "[core::logging]")
    {
        // Other threads may still be logging during the shutdown. Their messages are allowed to be ignored, but it must be safe.
        std::atomic<bool> done{ false };

        std::jthread thread([&done]()
        {
            while (!done.load())
            {
                Logger::info("Still logging");
            }
        });

        for (auto i = 0u; i < 50u; ++i)
        {
            Logger::shutdown();
            Logger::initialize("test", false, false);
            Logger::addSink(new TestLoggingSink(captured));
        }

        captured->waitForCount(1u);
        done.store(true);
        thread.join();
        Logger::shutdown();

        REQUIRE(captured->get().empty() == false);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE_METHOD(LoggingWrapper, "Parameterized Logging", "[core::logging]")
    {
        Logger::info("This message is composed of ", 3, " distinct parameters.");

        const auto messages = captured->waitFor(1);

        REQUIRE(messages.size() == 1);
        REQUIRE(messages[0].contains("This message is composed of 3 distinct parameters."));
    } LITL_END_TEST_CASE

    LITL_TEST_CASE_METHOD(LoggingWrapper, "Convenience Logging", "[core::logging]")
    {
        litl::logInfo("Hello, World!");
        litl::logInfo("Hello, ", "World!");

        const auto messages = captured->waitFor(2);

        REQUIRE(messages.size() == 2);
        REQUIRE(messages[0].contains("Hello, World!"));
        REQUIRE(messages[1].contains("Hello, World!"));
    } LITL_END_TEST_CASE

    LITL_TEST_CASE_METHOD(LoggingWrapper, "File Capture Logging", "[core::logging]")
    {
        LITL_LOG_CRITICAL_CAPTURE("Something really bad happened!");

        const auto messages = captured->waitFor(1);

        REQUIRE(messages.size() == 1);
        REQUIRE(messages[0].contains("Something really bad happened!"));
        REQUIRE(messages[0].contains("logging_tests.cpp@"));
    } LITL_END_TEST_CASE

    LITL_TEST_CASE_METHOD(LoggingWrapper, "Assert Without Message", "[core::logging]")
    {
        // Used to crash, as the message of the assert is null.
        [](bool value) -> void { LITL_ASSERT(value, ); }(false);

        const auto messages = captured->waitFor(1);

        REQUIRE(messages.size() == 1);
        REQUIRE(messages[0].contains("Assert 'value'"));
    } LITL_END_TEST_CASE
}
