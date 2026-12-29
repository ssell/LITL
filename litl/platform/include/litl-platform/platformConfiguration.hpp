#ifndef LITL_PLATFORM_CONFIGURATION_H__
#define LITL_PLATFORM_CONFIGURATION_H__

#include <cstdint>

#include "litl-core/api.hpp"
#include "litl-platform/platformTypes.hpp"
#include "litl-platform/window/windowConfiguration.hpp"
#include "litl-platform/input/inputConfiguration.hpp"

namespace litl
{
    struct PlatformConfiguration
    {
        /// <summary>
        /// The library used by the platform backend.
        /// </summary>
        PlatformType platformType = PlatformType::Glfw;

        /// <summary>
        /// Window-specific settings.
        /// </summary>
        WindowConfiguration window{};

        /// <summary>
        /// Input-specific settings.
        /// </summary>
        InputConfiguration input{};

        LITL_API void sanitize() noexcept;
    };
}

#endif