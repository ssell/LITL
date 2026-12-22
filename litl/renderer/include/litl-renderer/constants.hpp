#ifndef LITL_RENDERER_CONSTANTS_H__
#define LITL_RENDERER_CONSTANTS_H__

#include <cstdint>

namespace litl::constants
{
    /// <summary>
    /// Typically should be 1-2.
    /// </summary>
    static constexpr uint32_t MaxFramesInFlight = 4u;

    /// <summary>
    /// A push-constant structure can not exceed this size (in bytes).
    /// </summary>
    static constexpr uint32_t MaxPushConstantSize = 128u;

    /// <summary>
    /// Maximum number of color attachments in one rendering scope and on one pipeline.
    /// 8 is the minimum every Vulkan 1.4 device supports.
    /// </summary>
    static constexpr uint32_t MaxColorAttachments = 8u;
}

#endif