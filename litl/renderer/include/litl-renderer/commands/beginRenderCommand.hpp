#ifndef LITL_RENDERER_COMMANDS_BEGIN_RENDER_H__
#define LITL_RENDERER_COMMANDS_BEGIN_RENDER_H__

#include <array>
#include <optional>

#include "litl-core/math/types.hpp"
#include "litl-renderer/constants.hpp"
#include "litl-renderer/resources/texture.hpp"
#include "litl-renderer/enums.hpp"

namespace litl
{
    struct ColorAttachmentDescriptor
    {
        /// <summary>
        /// The color texture. If not specified (left at default value), then the current swapchain image will be used.
        /// </summary>
        TextureResourceHandle colorTexture{};

        /// <summary>
        /// How are the contents treated at the beginning of the pass?
        /// </summary>
        LoadOperationType loadOp = LoadOperationType::Load;

        /// <summary>
        /// How are the contents treated at the end of the pass?
        /// </summary>
        StoreOperationType storeOp = StoreOperationType::Store;

        /// <summary>
        /// The color value to clear to.
        /// </summary>
        color clearColor = { 0.0f, 0.0f, 0.0f, 1.0f };

        /// <summary>
        /// Optional resolve texture (MSAA)
        /// </summary>
        TextureResourceHandle resolveTexture{};
    };

    struct DepthAttachmentDescriptor
    {
        /// <summary>
        /// The depth texture. If not specified (left at default value), then the current swapchain depth texture will be used.
        /// </summary>
        TextureResourceHandle depthTexture{};

        /// <summary>
        /// How are the contents treated at the beginning of the pass?
        /// </summary>
        LoadOperationType loadOp = LoadOperationType::Load;

        /// <summary>
        /// How are the contents treated at the end of the pass?
        /// </summary>
        StoreOperationType storeOp = StoreOperationType::Store;

        /// <summary>
        /// The depth value to clear to.
        /// Note we use a reversed depth buffer for the main camera, so the far plane sits at 0.
        /// </summary>
        float clearDepth = 0.0f;

        /// <summary>
        /// The stencil value to clear to.
        /// </summary>
        uint32_t clearStencil = 0u;

        /// <summary>
        /// Attach the depth texture in the DepthStencilReadOnly layout: it can be tested against, and sampled in the same pass, but not written.
        /// Every pipeline used in the pass must have depth and stencil writes disabled, loadOp must not be Clear, and
        /// storeOp should be None, as both Store and DontCare count as writes.
        /// </summary>
        bool readOnly = false;
    };

    /// <summary>
    /// The type of color/depth attachment specified in the command.
    /// </summary>
    enum class RenderAttachmentType : uint8_t
    {
        /// <summary>
        /// Indicates that this attachment type is not used.
        /// </summary>
        None = 0u,

        /// <summary>
        /// Indicates that this attachment type is used and is provided.
        /// </summary>
        Supplied = 1u,

        /// <summary>
        /// Indicates that this attachment type is used and is the swapchain (not provided directly by the user).
        /// </summary>
        Swapchain = 2u
    };

    struct BeginRenderCommand
    {
        RenderAttachmentType colorAttachmentType{ RenderAttachmentType::Swapchain };

        /// <summary>
        /// The color attachments, where entry N is the output of SV_Target N. Only the first colorAttachmentCount are used.
        /// All of them must be the same size. Ignored if colorAttachmentType is None.
        /// </summary>
        std::array<ColorAttachmentDescriptor, constants::MaxColorAttachments> colorAttachments{};

        /// <summary>
        /// Number of entries in colorAttachments. Must be 1 if colorAttachmentType is Swapchain.
        /// </summary>
        uint32_t colorAttachmentCount{ 1u };

        RenderAttachmentType depthAttachmentType{ RenderAttachmentType::None };
        std::optional<DepthAttachmentDescriptor> depthAttachment{ std::nullopt };

        /// <summary>
        /// Both .offset and .extents are normalized coordinates within the target texture.
        /// </summary>
        rect2D area = { .offset = { 0.0f, 0.0f }, .extents = { 1.0f, 1.0f } };

        /// <summary>
        /// Which layer we are rendering into. Should be 0 if the target texture is not an array.
        /// Otherwise this is the 0-based array index.
        /// </summary>
        uint32_t layer = 0u;

        /// <summary>
        /// The number of layers to render into in a single pass. Typically 1.
        /// </summary>
        uint32_t layerCount = 1u;

        uint32_t viewMask = 0;
    };
}

#endif