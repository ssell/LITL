#include <optional>
#include <string>
#include <thread>

#include "litl-core/logging/sinks/loggingSink.hpp"
#include "litl-core/containers/concurrentQueue.hpp"

namespace litl
{
    struct LoggingSink::Impl
    {
        ConcurrentQueue<std::string> queue;
        std::jthread jobThread;
    };

    LoggingSink::LoggingSink()
        : m_pImpl(new Impl{})
    {
        // Start the thread only once m_pImpl is set, as the thread makes use of it.
        m_pImpl->jobThread = std::jthread{ [this]() { this->run(); } };
    }

    LoggingSink::~LoggingSink()
    {
        // If stop was not called, then what is still in the queue has to be dropped. The derived sink
        // is already destroyed at this point, and so there is no processMessage left to call.
        m_pImpl->queue.clear();
        stop();

        delete m_pImpl;
    }

    void LoggingSink::enqueue(std::string const& message)
    {
        m_pImpl->queue.enqueue(message);
    }

    void LoggingSink::stop()
    {
        m_pImpl->queue.shutdown();

        if (m_pImpl->jobThread.joinable())
        {
            m_pImpl->jobThread.join();
        }
    }

    void LoggingSink::run()
    {
        // Returns null only once the queue is both shutdown and empty, so everything enqueued before a stop is still processed.
        while (auto message = m_pImpl->queue.dequeueWait())
        {
            processMessage(*message);
        }
    }
}
