#ifndef LITL_CORE_LOGGING_LOGGING_H__
#define LITL_CORE_LOGGING_LOGGING_H__

#include <array>
#include <chrono>
#include <format>
#include <string>
#include <string_view>
#include <sstream>

#include "litl-core/api.hpp"
#include "litl-core/logging/logLevel.hpp"

#ifndef LITL_LOG_LEVEL
#define LITL_LOG_LEVEL LITL_LOG_LEVEL_TRACE
#endif

namespace litl
{
    class LoggingSink;

    class Logger
    {
    public:

        /// <summary>
        /// Starts the logger. Does nothing if it is already running.
        /// </summary>
        /// <param name="logName">Name of the log file, without the extension. Only used by the file sink.</param>
        LITL_API static void initialize(char const* logName, bool consoleSink, bool fileSink);

        /// <summary>
        /// Blocks until all messages logged so far have been processed by every sink, and then destroys the sinks.
        /// Messages logged after this are ignored, unless the logger is initialized again. Called automatically on a normal exit.
        /// </summary>
        LITL_API static void shutdown();

        /// <summary>
        /// Adds a custom sink. It receives all messages which are processed from now on.
        /// The logger takes ownership of the sink, and deletes it on shutdown (or immediately if the logger is not running).
        /// </summary>
        LITL_API static void addSink(LoggingSink* sink);

        template<typename... Args>
        static void log(LogLevel logLevel, Args&&... args)
        {
            if (LITL_LOG_LEVEL >= static_cast<unsigned>(logLevel))
            {
                formatMessage(logLevel, std::forward<Args>(args)...);
            }
        }

        template<typename... Args>
        static void trace(Args&&... args)
        {
#if LITL_LOG_LEVEL >= LITL_LOG_LEVEL_TRACE
            formatMessage(LogLevel::Trace, std::forward<Args>(args)...);
#endif
        }

        template<typename... Args>
        static void debug(Args&&... args)
        {
#if LITL_LOG_LEVEL >= LITL_LOG_LEVEL_DEBUG
            formatMessage(LogLevel::Debug, std::forward<Args>(args)...);
#endif
        }

        template<typename... Args>
        static void info(Args&&... args)
        {
#if LITL_LOG_LEVEL >= LITL_LOG_LEVEL_INFO
            formatMessage(LogLevel::Info, std::forward<Args>(args)...);
#endif
        }

        template<typename... Args>
        static void warning(Args&&... args)
        {
#if LITL_LOG_LEVEL >= LITL_LOG_LEVEL_WARNING
            formatMessage(LogLevel::Warning, std::forward<Args>(args)...);
#endif
        }

        template<typename... Args>
        static void error(Args&&... args)
        {
#if LITL_LOG_LEVEL >= LITL_LOG_LEVEL_ERROR
            formatMessage(LogLevel::Error, std::forward<Args>(args)...);
#endif
        }

        template<typename... Args>
        static void critical(Args&&... args)
        {
#if LITL_LOG_LEVEL >= LITL_LOG_LEVEL_CRITICAL
            formatMessage(LogLevel::Critical, std::forward<Args>(args)...);
#endif
        }

        static std::string formatFileCapture(char const* file, int line)
        {
            std::ostringstream oss;
            (oss << " [" << file << "@" << line << "]");

            return oss.str();
        }

    protected:

    private:

        // Defined here because formatMessage is a template, and so also used outside of the engine DLL. Data can not be used across DLLs without dllimport.
        static constexpr std::array<std::string_view, 7> LogLevelNames{ "[CRITICAL] ", "[ERROR] ", "[WARNING] ", "[INFO] ", "[DEBUG] ", "[TRACE] ", "[?] " };

        template<typename... Args>
        static void formatMessage(LogLevel logLevel, Args&&... args)
        {
            const auto now = std::chrono::system_clock::now();

            std::ostringstream oss;
            oss << std::format("[{:%Y-%m-%dT%H:%M:%S}] ", now) << LogLevelNames.at(logLevel);
            (oss << ... << std::forward<Args>(args));

            logMessage(logLevel, oss.str());
        }

        LITL_API static void logMessage(LogLevel logLevel, std::string const& message);
    };
}

namespace litl
{
    /**
     * Note here we prefer a free forwarding convenience function instead of macros.
     * A macro such as the one below suffers from several problems.
     *
     *     #define LITL_LOG_TRACE(...) litl::Logger::trace(__VA_ARGS__)
     *
     * 1. No type safety or scope awareness. Macros are text substitution.
     * 2. Loss of overload resolution. If logger is updated to support std::format as an overload, then the macro can not resolve the target.
     * 3. Debugging is worse. Breakpoints go to logger, not the call site, and errors reference the macro body not the user code.
     */

    template<typename... Args>
    inline void logTrace(Args&&... args)
    {
        litl::Logger::trace(std::forward<Args>(args)...);
    }

    template<typename... Args>
    inline void logDebug(Args&&... args)
    {
        litl::Logger::debug(std::forward<Args>(args)...);
    }

    template<typename... Args>
    inline void logInfo(Args&&... args)
    {
        litl::Logger::info(std::forward<Args>(args)...);
    }

    template<typename... Args>
    inline void logWarning(Args&&... args)
    {
        litl::Logger::warning(std::forward<Args>(args)...);
    }

    template<typename... Args>
    inline void logError(Args&&... args)
    {
        litl::Logger::error(std::forward<Args>(args)...);
    }

    template<typename... Args>
    inline void logCritical(Args&&... args)
    {
        litl::Logger::critical(std::forward<Args>(args)...);
    }
}

// Macro here only for file/line capture. Use other options if file/line capture is not needed.

#define LITL_LOG_TRACE_CAPTURE(...)    litl::Logger::trace(__VA_ARGS__, litl::Logger::formatFileCapture(__FILE__, __LINE__))
#define LITL_LOG_DEBUG_CAPTURE(...)    litl::Logger::debug(__VA_ARGS__, litl::Logger::formatFileCapture(__FILE__, __LINE__))
#define LITL_LOG_INFO_CAPTURE(...)     litl::Logger::info(__VA_ARGS__, litl::Logger::formatFileCapture(__FILE__, __LINE__))
#define LITL_LOG_WARNING_CAPTURE(...)  litl::Logger::warning(__VA_ARGS__, litl::Logger::formatFileCapture(__FILE__, __LINE__))
#define LITL_LOG_ERROR_CAPTURE(...)    litl::Logger::error(__VA_ARGS__, litl::Logger::formatFileCapture(__FILE__, __LINE__))
#define LITL_LOG_CRITICAL_CAPTURE(...) litl::Logger::critical(__VA_ARGS__, litl::Logger::formatFileCapture(__FILE__, __LINE__))

#endif