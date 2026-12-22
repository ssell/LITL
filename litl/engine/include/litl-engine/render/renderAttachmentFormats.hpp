#ifndef LITL_ENGINE_RENDER_ATTACHMENT_FORMATS_H__
#define LITL_ENGINE_RENDER_ATTACHMENT_FORMATS_H__

#include <array>
#include <cstdint>

#include "litl-core/formats/dataFormats.hpp"
#include "litl-renderer/constants.hpp"

namespace litl
{
    /// <summary>
    /// The formats of the attachments a pass renders into. A graphics pipeline must be created with the same formats as the pass it is used in.
    ///
    /// These may differ from the format of the swapchain. For example, for HDR lighting the scene format may be RGBA16_SFloat while the 
    /// swapchain is still RGBA8_UNorm.
    /// </summary>
    struct RenderAttachmentFormats
    {
        /// <summary>
        /// Entry N is the format of SV_Target N. Entries from colorCount onwards must stay Undefined, or equality breaks.
        /// </summary>
        std::array<DataFormat, constants::MaxColorAttachments> colors{};
        uint32_t colorCount{ 0u };
        DataFormat depth{ DataFormat::Undefined };

        /// <summary>
        /// One color attachment, plus an optional depth attachment.
        /// </summary>
        [[nodiscard]] static constexpr RenderAttachmentFormats single(DataFormat color, DataFormat depth) noexcept
        {
            return RenderAttachmentFormats{ .colors = { color }, .colorCount = 1u, .depth = depth };
        }

        [[nodiscard]] static constexpr RenderAttachmentFormats depthOnly(DataFormat depth) noexcept
        {
            return RenderAttachmentFormats{ .depth = depth };
        }

        bool operator==(RenderAttachmentFormats const&) const = default;
    };
}

#endif