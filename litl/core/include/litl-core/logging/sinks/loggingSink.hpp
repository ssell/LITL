#ifndef LITL_CORE_LOGGING_LOGGING_SINK_H__
#define LITL_CORE_LOGGING_LOGGING_SINK_H__

#include <string>

#include "litl-core/api.hpp"

namespace litl
{
    /// <summary>
    /// Base for all sinks. Each sink processes its messages on its own thread, so a slow sink does not block the others.
    /// </summary>
    class LoggingSink
    {
    public:

        LITL_API LoggingSink();
        LITL_API virtual ~LoggingSink();

        LoggingSink(LoggingSink const&) = delete;
        LoggingSink& operator=(LoggingSink const&) = delete;

        LITL_API void enqueue(std::string const& message);

        /// <summary>
        /// Processes all messages that are still in the queue and then stops the thread. The sink can not be restarted.
        /// Has to be called before the sink is destroyed, otherwise remaining messages are lost. The Logger does this for the sinks it owns.
        /// </summary>
        LITL_API void stop();

    protected:

        /// <summary>
        /// Called on the thread of the sink, one message at a time.
        /// </summary>
        virtual void processMessage(std::string const& message) = 0;

    private:

        void run();

        struct Impl;
        Impl* m_pImpl;
    };
}

#endif