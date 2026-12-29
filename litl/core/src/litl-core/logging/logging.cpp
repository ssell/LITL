#include <memory>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "litl-core/containers/concurrentQueue.hpp"
#include "litl-core/logging/logging.hpp"
#include "litl-core/logging/sinks/loggingSink.hpp"
#include "litl-core/logging/sinks/consoleSink.hpp"
#include "litl-core/logging/sinks/fileSink.hpp"

namespace litl
{
    class LogProcessor
    {
    public:

        LogProcessor(char const* logName, bool consoleSink, bool fileSink)
        {
            if (consoleSink)
            {
                m_sinks.emplace_back(std::make_unique<ConsoleLoggingSink>());
            }

            if (fileSink)
            {
                const auto fileName = std::string(logName) + ".log";
                m_sinks.emplace_back(std::make_unique<FileLoggingSink>(fileName.c_str()));
            }

            // Start the thread last, as it makes use of all the other members.
            m_processingThread = std::jthread{ [this]() { this->run(); } };
        }

        ~LogProcessor()
        {
            // First hand all remaining messages to the sinks, and then let each sink finish with them.
            m_messageQueue.shutdown();
            m_processingThread.join();

            for (auto& sink : m_sinks)
            {
                sink->stop();
            }
        }

        void addSink(std::unique_ptr<LoggingSink> sink)
        {
            std::lock_guard<std::mutex> lock(m_sinkMutex);
            m_sinks.emplace_back(std::move(sink));
        }

        void enqueueMessage(std::string const& message)
        {
            m_messageQueue.enqueue(message);
        }

    private:

        void run()
        {
            // Returns null only once the queue is both shutdown and empty.
            while (auto message = m_messageQueue.dequeueWait())
            {
                std::lock_guard<std::mutex> lock(m_sinkMutex);

                for (auto& sink : m_sinks)
                {
                    sink->enqueue(*message);
                }
            }
        }

        std::mutex m_sinkMutex;
        std::vector<std::unique_ptr<LoggingSink>> m_sinks;
        ConcurrentQueue<std::string> m_messageQueue;
        std::jthread m_processingThread;
    };

    namespace
    {
        // Guards the pointer, so that the processor can not be destroyed while another thread is handing it a message.
        // The pointer is a raw one so that it is still safe to log (to nowhere) from destructors that run after LogExitGuard.
        std::shared_mutex processorMutex;
        constinit LogProcessor* pProcessor = nullptr;

        /// <summary>
        /// Makes sure that remaining messages are processed on exit, even if shutdown is never explicitly called.
        /// </summary>
        struct LogExitGuard
        {
            ~LogExitGuard()
            {
                Logger::shutdown();
            }
        };

        LogExitGuard logExitGuard;
    }

    constinit const std::array<std::string_view, 7> Logger::LogLevelNames = { "[CRITICAL] ", "[ERROR] ", "[WARNING] ", "[INFO] ", "[DEBUG] ", "[TRACE] ", "[?] " };

    void Logger::initialize(char const* logName, bool consoleSink, bool fileSink)
    {
        std::unique_lock<std::shared_mutex> lock(processorMutex);

        if (pProcessor == nullptr)
        {
            pProcessor = new LogProcessor(logName, consoleSink, fileSink);
        }
    }

    void Logger::shutdown()
    {
        LogProcessor* processor = nullptr;

        {
            std::unique_lock<std::shared_mutex> lock(processorMutex);
            processor = std::exchange(pProcessor, nullptr);
        }

        // Waits for the sinks. This has to be outside of the lock, otherwise a sink which itself logs something would deadlock.
        delete processor;
    }

    void Logger::addSink(LoggingSink* sink)
    {
        std::unique_ptr<LoggingSink> ownedSink(sink);
        std::shared_lock<std::shared_mutex> lock(processorMutex);

        if (pProcessor != nullptr)
        {
            pProcessor->addSink(std::move(ownedSink));
        }
    }

    void Logger::logMessage([[maybe_unused]] LogLevel logLevel, std::string const& message)
    {
        std::shared_lock<std::shared_mutex> lock(processorMutex);

        if (pProcessor != nullptr)
        {
            pProcessor->enqueueMessage(message);
        }
    }
}
