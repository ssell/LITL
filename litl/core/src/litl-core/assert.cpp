#include <cstdlib>

#include "litl-core/assert.hpp"
#include "litl-core/logging/logging.hpp"

namespace litl::internal
{
    namespace
    {
        /// <summary>
        /// The message is null for asserts without one, and streaming a null string is undefined behavior.
        /// </summary>
        char const* messageOrEmpty(char const* message) noexcept
        {
            return (message != nullptr) ? message : "";
        }
    }

    AssertHandler& Assert::getAssertHandler()
    {
        static AssertHandler handler = [](char const* expression, char const* message, char const* file, uint32_t line)
            {
                logError("Assert '", expression, "' with message '", messageOrEmpty(message), "' triggered in '", file, "@", line, "'");
            };

        return handler;
    }

    AssertHandler& Assert::getFatalAssertHandler()
    {
        static AssertHandler handler = [](char const* expression, char const* message, char const* file, uint32_t line)
            {
                logError("Fatal assert '", expression, "' with message '", messageOrEmpty(message), "' triggered in '", file, "@", line, "'");
                Logger::shutdown();         // The logger is asynchronous. Without this the abort happens before the message is written.
                std::abort();
            };

        return handler;
    }
}
