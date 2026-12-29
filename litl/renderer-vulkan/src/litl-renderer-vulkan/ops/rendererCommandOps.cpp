#include <array>

#include "litl-renderer-vulkan/renderer.hpp"
#include "litl-renderer-vulkan/conversions.hpp"
#include "litl-core/assert.hpp"

namespace litl::vulkan
{
    // -------------------------------------------------------------------------------------
    // Internal Utilities
    // -------------------------------------------------------------------------------------

    CommandBufferResource* unwrapCommandBuffer(litl::RendererContext* context, CommandBufferHandle handle) noexcept
    {
        auto* vulkanContext = unwrap(context);

        if (vulkanContext != nullptr)
        {
            return vulkanContext->resources.getCommandBuffer(handle);
        }

        return nullptr;
    }

    bool isValid(CommandBufferResource* resource) noexcept
    {
        return (resource != nullptr) && (resource->vkCommandBuffer != VK_NULL_HANDLE);
    }

    struct BoundPipeline
    {
        GraphicsPipelineResource* graphics = nullptr;
        ComputePipelineResource* compute = nullptr;

        [[nodiscard]] constexpr bool isValid() const noexcept
        {
            return (graphics != nullptr) || (compute != nullptr);
        }

        [[nodiscard]] VkPipelineLayout getPipelineLayout() const noexcept
        {
            if (graphics != nullptr)
            {
                return graphics->pipeline.vkPipelineLayout;
            }
            else if (compute != nullptr)
            {
                return compute->pipeline.vkPipelineLayout;
            }

            return VK_NULL_HANDLE;
        }

        [[nodiscard]] PipelineResourceBinding const* getResourceBinding(StringId id) const noexcept
        {
            if (graphics != nullptr)
            {
                return graphics->pipeline.resourceMap.getResourceBinding(id);
            }
            else if (compute != nullptr)
            {
                return compute->pipeline.resourceMap.getResourceBinding(id);
            }

            return nullptr;
        }

        [[nodiscard]] VkDescriptorSetLayout getSetLayout(uint32_t set) const noexcept
        {
            if (graphics != nullptr)
            {
                if (graphics->pipeline.setLayouts.size() > set)
                {
                    return graphics->pipeline.setLayouts[set];
                }
            }
            else if (compute != nullptr)
            {
                if (compute->pipeline.setLayouts.size() > set)
                {
                    return compute->pipeline.setLayouts[set];
                }
            }

            return VK_NULL_HANDLE;
        }
    };

    BoundPipeline getBoundPipeline(RendererContext* vulkanContext, CommandBufferResource* commandBuffer, PipelineBindType bindType)
    {
        switch (bindType)
        {
        case PipelineBindType::Graphics:
            return BoundPipeline{ .graphics = vulkanContext->resources.getGraphicsPipeline(commandBuffer->boundGraphicsPipeline) };

        case PipelineBindType::Compute:
            return BoundPipeline{ .compute = vulkanContext->resources.getComputePipeline(commandBuffer->boundComputePipeline) };

        default:
            logError("Unknown PipelineBindType of ", static_cast<uint32_t>(bindType), " provided to getBoundPipeline");
            return {};
        }
    }

    // -------------------------------------------------------------------------------------
    // General
    // -------------------------------------------------------------------------------------

    CommandBufferHandle cmdBeginFrame(litl::RendererContext* context) noexcept
    {
        auto& frameSync = unwrap(context)->getCurrFrameSyncInfo();
        auto commandBufferHandle = frameSync.commandBuffer;

        if (!cmdBegin(context, commandBufferHandle))
        {
            return {};  // return invalid handle (.isValid() == false)
        }

        // Timestamp queries must be reset before they are written. Done first thing in the frame, outside of any rendering.
        auto* commandBuffer = unwrapCommandBuffer(context, commandBufferHandle);
        frameSync.timestampQueries->cmdReset(commandBuffer->vkCommandBuffer);

        return commandBufferHandle;
    }

    void cmdBeginGpuScope(litl::RendererContext* context, CommandBufferHandle handle, std::string_view name) noexcept
    {
        auto& frameSync = unwrap(context)->getCurrFrameSyncInfo();

        // The queries are reset and read back with the frame's own command buffer, so scopes are only recorded there.
        if (handle != frameSync.commandBuffer)
        {
            return;
        }

        auto* commandBuffer = unwrapCommandBuffer(context, handle);

        if (isValid(commandBuffer))
        {
            frameSync.timestampQueries->cmdBeginScope(commandBuffer->vkCommandBuffer, name);
        }
    }

    void cmdEndGpuScope(litl::RendererContext* context, CommandBufferHandle handle) noexcept
    {
        auto& frameSync = unwrap(context)->getCurrFrameSyncInfo();

        if (handle != frameSync.commandBuffer)
        {
            return;
        }

        auto* commandBuffer = unwrapCommandBuffer(context, handle);

        if (isValid(commandBuffer))
        {
            frameSync.timestampQueries->cmdEndScope(commandBuffer->vkCommandBuffer);
        }
    }

    bool cmdBegin(litl::RendererContext* context, CommandBufferHandle handle) noexcept
    {
        auto* commandBuffer = unwrapCommandBuffer(context, handle);

        if (!isValid(commandBuffer))
        {
            return false;
        }

        VkCommandBufferBeginInfo info{
            .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO
        };

        if (commandBuffer->isTransient)
        {
            info.flags |= VkCommandBufferUsageFlagBits::VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        }
        else
        {
            commandBuffer->getDescriptorSetChangeTracker(PipelineBindType::Graphics).reset();
            commandBuffer->getDescriptorSetChangeTracker(PipelineBindType::Compute).reset();
        }

        // A new recording starts with nothing bound on the GPU side. Forget the handles bound in the previous recording,
        // otherwise cmdBind*Pipeline early-outs on a matching handle and the pipeline (and texture table) never gets bound.
        // Done here rather than in cmdEnd so a recording that never reached cmdEnd can't leak its state either.
        commandBuffer->boundGraphicsPipeline = {};
        commandBuffer->boundComputePipeline = {};

        return (vkBeginCommandBuffer(commandBuffer->vkCommandBuffer, &info) == VK_SUCCESS);
    }

    bool cmdEnd(litl::RendererContext* context, CommandBufferHandle handle) noexcept
    {
        auto* commandBuffer = unwrapCommandBuffer(context, handle);

        if (!isValid(commandBuffer))
        {
            return false;
        }

        return vkEndCommandBuffer(commandBuffer->vkCommandBuffer) == VK_SUCCESS;
    }

    [[nodiscard]] std::optional<VkRenderingAttachmentInfo> createCmdBeginRenderColorAttachment(BeginRenderCommand const& command, uint32_t attachmentIndex, RendererContext* vulkanContext) noexcept
    {
        const ColorAttachmentDescriptor& cmdColorAttachment = command.colorAttachments[attachmentIndex];

        VkRenderingAttachmentInfo colorAttachment{};
        colorAttachment.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        colorAttachment.imageView = VK_NULL_HANDLE;
        colorAttachment.imageLayout = toVkImageLayout(ImageLayoutType::Color);
        colorAttachment.resolveMode = VK_RESOLVE_MODE_NONE;
        colorAttachment.clearValue = VkClearValue{ .color = toVkClearColorValue(cmdColorAttachment.clearColor) };

        if (command.colorAttachmentType == RenderAttachmentType::Supplied)
        {
            TextureResource const* colorTexture = vulkanContext->resources.getTexture(cmdColorAttachment.colorTexture);

            if (colorTexture == nullptr)
            {
                return std::nullopt;
            }

            colorAttachment.imageView = colorTexture->getAttachmentView(command.layer);
            colorAttachment.loadOp = toVkAttachmentLoadOp(cmdColorAttachment.loadOp);
            colorAttachment.storeOp = toVkAttachmentStoreOp(cmdColorAttachment.storeOp);

            const VkExtent2D textureSize{ .width = colorTexture->descriptor.width, .height = colorTexture->descriptor.height };

            if (attachmentIndex == 0u)
            {
                vulkanContext->drawInfo.targetTextureSize = textureSize;
            }
            else if ((textureSize.width != vulkanContext->drawInfo.targetTextureSize.width) || (textureSize.height != vulkanContext->drawInfo.targetTextureSize.height))
            {
                logError("Color attachment ", attachmentIndex, " is a different size than color attachment 0.");
                return std::nullopt;
            }
        }
        else if (command.colorAttachmentType == RenderAttachmentType::Swapchain)
        {
            colorAttachment.imageView = vulkanContext->swapChain.vkSwapChainImageViews[vulkanContext->swapChain.swapChainImageIndex];
            colorAttachment.loadOp = toVkAttachmentLoadOp(cmdColorAttachment.loadOp);
            colorAttachment.storeOp = toVkAttachmentStoreOp(cmdColorAttachment.storeOp);
            vulkanContext->drawInfo.targetTextureSize = vulkanContext->swapChain.vkSwapChainExtent;
        }


        return colorAttachment;
    }

    [[nodiscard]] std::optional<VkRenderingAttachmentInfo> createCmdBeginRenderDepthAttachment(BeginRenderCommand const& command, RendererContext* vulkanContext, bool& hasStencil) noexcept
    {
        hasStencil = false;
        vulkanContext->drawInfo.depthFormat = VK_FORMAT_UNDEFINED;
        vulkanContext->drawInfo.stencilFormat = VK_FORMAT_UNDEFINED;

        if (command.depthAttachmentType == RenderAttachmentType::None)
        {
            return std::nullopt;
        }

        const DepthAttachmentDescriptor cmdDepthAttachment = command.depthAttachment.value_or({});

        TextureResource const* depthTexture = !cmdDepthAttachment.depthTexture.isValid() ?
            vulkanContext->resources.getTexture(vulkanContext->getCurrFrameDepthTexture()) :        // No depth texture supplied, use current frame depth texture
            vulkanContext->resources.getTexture(cmdDepthAttachment.depthTexture);                     // Use provided depth texture.

        if (depthTexture == nullptr)
        {
            return std::nullopt;
        }

        VkRenderingAttachmentInfo depthAttachment{};
        depthAttachment.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        depthAttachment.imageLayout = toVkImageLayout(cmdDepthAttachment.readOnly ? ImageLayoutType::DepthStencilReadOnly : ImageLayoutType::DepthStencil);
        depthAttachment.resolveMode = VK_RESOLVE_MODE_NONE;

        const auto dataFormat = fromVkFormat(depthTexture->vkFormat);

        if (dataFormatHasDepth(dataFormat))
        {
            vulkanContext->drawInfo.depthFormat = depthTexture->vkFormat;

            if (dataFormatHasStencil(dataFormat))
            {
                vulkanContext->drawInfo.stencilFormat = depthTexture->vkFormat;
                hasStencil = true;
            }

            depthAttachment.imageView = depthTexture->getAttachmentView(command.layer);
            depthAttachment.loadOp = toVkAttachmentLoadOp(cmdDepthAttachment.loadOp);
            depthAttachment.storeOp = toVkAttachmentStoreOp(cmdDepthAttachment.storeOp);
            depthAttachment.clearValue = VkClearValue{
                .depthStencil = VkClearDepthStencilValue{
                    .depth = cmdDepthAttachment.clearDepth,
                    .stencil = cmdDepthAttachment.clearStencil
                }
            };

            if (command.colorAttachmentType == RenderAttachmentType::None)
            {
                vulkanContext->drawInfo.targetTextureSize = VkExtent2D{ .width = depthTexture->descriptor.width, .height = depthTexture->descriptor.height };
            }
        }

        return depthAttachment;
    }

    bool cmdBeginRender(litl::RendererContext* context, CommandBufferHandle handle, BeginRenderCommand const& command) noexcept
    {
        auto* vulkanContext = unwrap(context);
        auto* commandBuffer = unwrapCommandBuffer(context, handle);

        if (!isValid(commandBuffer))
        {
            return false;
        }

        // ---------------------------------------------------------------------------------
        // Get Attachments
        // ---------------------------------------------------------------------------------

        bool hasStencil{ false };

        const uint32_t colorAttachmentCount = (command.colorAttachmentType != RenderAttachmentType::None) ? command.colorAttachmentCount : 0u;

        if (colorAttachmentCount > constants::MaxColorAttachments)
        {
            logError("cmdBeginRender called with ", colorAttachmentCount, " color attachments, but the maximum is ", constants::MaxColorAttachments, ".");
            return false;
        }

        if ((command.colorAttachmentType == RenderAttachmentType::Swapchain) && (colorAttachmentCount != 1u))
        {
            logError("cmdBeginRender to the swapchain requires exactly 1 color attachment, but was called with ", colorAttachmentCount, ".");
            return false;
        }

        std::array<VkRenderingAttachmentInfo, constants::MaxColorAttachments> colorAttachments{};

        for (uint32_t i = 0u; i < colorAttachmentCount; ++i)
        {
            const auto colorAttachment = createCmdBeginRenderColorAttachment(command, i, vulkanContext);

            if (!colorAttachment.has_value())
            {
                logError("Failed to retrieve color attachment ", i, " for cmdBeginRender.");
                return false;
            }

            colorAttachments[i] = *colorAttachment;
        }

        const auto depthAttachment = createCmdBeginRenderDepthAttachment(command, vulkanContext, hasStencil);

        const auto* depthAttachmentPtr = (depthAttachment.has_value() ? &depthAttachment.value() : nullptr);

        if ((command.depthAttachmentType != RenderAttachmentType::None) && !depthAttachment.has_value())
        {
            logError("Failed to retrieve depth attachment for cmdBeginRender.");
            return false;
        }

        // ---------------------------------------------------------------------------------
        // vkCmdBeginRendering
        // ---------------------------------------------------------------------------------

        const VkRenderingInfo renderingInfo{
            .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
            .flags = 0,
            .renderArea = VkRect2D {            // both command.area.offset and command.area.extents are vectors in normalized texture space on the range of [0, 1]
                .offset = VkOffset2D {
                    .x = static_cast<int32_t>(vulkanContext->drawInfo.targetTextureSize.width * command.area.offset.x()),
                    .y = static_cast<int32_t>(vulkanContext->drawInfo.targetTextureSize.height * command.area.offset.y())
                },
                .extent = (command.colorAttachmentType == RenderAttachmentType::Swapchain) ?
                        vulkanContext->swapChain.vkSwapChainExtent :
                        VkExtent2D {
                            .width = static_cast<uint32_t>(vulkanContext->drawInfo.targetTextureSize.width * command.area.extents.x()),
                            .height = static_cast<uint32_t>(vulkanContext->drawInfo.targetTextureSize.height * command.area.extents.y())
                        }
            },
            .layerCount = command.layerCount,
            .viewMask = command.viewMask,                       // the graphics pipeline view mask must match this
            .colorAttachmentCount = colorAttachmentCount,
            .pColorAttachments = colorAttachments.data(),
            .pDepthAttachment = depthAttachmentPtr,
            .pStencilAttachment = (hasStencil ? depthAttachmentPtr : nullptr)
        };

        vkCmdBeginRendering(commandBuffer->vkCommandBuffer, &renderingInfo);

        return true;
    }

    void cmdEndRender(litl::RendererContext* context, CommandBufferHandle handle) noexcept
    {
        auto* commandBuffer = unwrapCommandBuffer(context, handle);

        if (!isValid(commandBuffer))
        {
            return;
        }

        vkCmdEndRendering(commandBuffer->vkCommandBuffer);
    }

    namespace
    {
        [[nodiscard]] bool createVkImageMemoryBarrier2(RendererContext* vulkanContext, PipelineBarrierCommand const& command, VkImageMemoryBarrier2& barrier)
        {
            VkImage vkImage = VK_NULL_HANDLE;
            VkImageSubresourceRange subresourceRange{};

            if (command.texture.isValid())
            {
                auto* texture = vulkanContext->resources.getTexture(command.texture);

                if (texture == nullptr)
                {
                    logError("Failed to issue cmdPipelineBarrier - failed to retrieve texture specified in command.");
                    return false;
                }

                vkImage = texture->vkImage;
                subresourceRange = texture->vkImageSubresourceRange;
                subresourceRange.baseArrayLayer += command.layer;          // relative to the resource's base, same as stagingTexture.cpp:159
                subresourceRange.layerCount = command.layerCount;

                LITL_ASSERT((subresourceRange.baseArrayLayer + subresourceRange.layerCount) <= texture->vkImageSubresourceRange.layerCount, false);

                // A mipCount of ~0u is all of the remaining mips. Resolved here so that the range can be validated.
                const uint32_t textureMipCount = texture->vkImageSubresourceRange.levelCount;

                LITL_ASSERT_MSG(command.mipLevel < textureMipCount, "cmdPipelineBarrier mipLevel is out of bounds.", false);

                const uint32_t remainingMipCount = textureMipCount - command.mipLevel;
                const uint32_t mipCount = (command.mipCount == VK_REMAINING_MIP_LEVELS) ? remainingMipCount : command.mipCount;

                LITL_ASSERT_MSG((mipCount > 0u) && (mipCount <= remainingMipCount), "cmdPipelineBarrier mipCount is out of bounds.", false);

                subresourceRange.baseMipLevel += command.mipLevel;
                subresourceRange.levelCount = mipCount;
            }
            else
            {
                // Default to the swapchain texture if no texture is specified.
                if ((command.toLayout == ImageLayoutType::DepthStencil) || (command.toLayout == ImageLayoutType::DepthStencilReadOnly))
                {
                    auto* depthTexture = vulkanContext->resources.getTexture(vulkanContext->getCurrFrameSyncInfo().depthTexture);

                    if (depthTexture == nullptr)
                    {
                        logError("Failed to issue cmdPipelineBarrier - failed to retrieve swapchain depth texture.");
                        return false;
                    }

                    vkImage = depthTexture->vkImage;
                    subresourceRange = depthTexture->vkImageSubresourceRange;

                    LITL_ASSERT((subresourceRange.baseArrayLayer + subresourceRange.layerCount) <= depthTexture->vkImageSubresourceRange.layerCount, false);
                }
                else
                {
                    vkImage = vulkanContext->swapChain.vkSwapChainImages[vulkanContext->swapChain.swapChainImageIndex];
                    subresourceRange = VkImageSubresourceRange{
                        .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                        .baseMipLevel = 0,
                        .levelCount = 1,
                        .baseArrayLayer = command.layer,
                        .layerCount = command.layerCount
                    };
                }
            }

            barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
            barrier.srcStageMask = toVkPipelineStageFlag(command.sourceStage);
            barrier.srcAccessMask = toVkAccessFlag(command.sourceAccess);
            barrier.dstStageMask = toVkPipelineStageFlag(command.destStage);
            barrier.dstAccessMask = toVkAccessFlag(command.destAccess);
            barrier.oldLayout = toVkImageLayout(command.fromLayout);
            barrier.newLayout = toVkImageLayout(command.toLayout);
            barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.image = vkImage;
            barrier.subresourceRange = subresourceRange;

            return true;
        }
    }

    void cmdPipelineBarrier(litl::RendererContext* context, CommandBufferHandle handle, PipelineBarrierCommand const& command) noexcept
    {
        auto* vulkanContext = unwrap(context);
        auto* commandBuffer = unwrapCommandBuffer(context, handle);

        if (!isValid(commandBuffer))
        {
            return;
        }

        VkImageMemoryBarrier2 barrier{};
        
        if (!createVkImageMemoryBarrier2(vulkanContext, command, barrier))
        {
            logError("Failed to create VkImageMemoryBarrier2");
            return;
        }

        const VkDependencyInfo info{
            .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
            .dependencyFlags = {},
            .imageMemoryBarrierCount = 1,
            .pImageMemoryBarriers = &barrier
        };

        vkCmdPipelineBarrier2(commandBuffer->vkCommandBuffer, &info);
    }

    void cmdPipelineBarriers(litl::RendererContext* context, CommandBufferHandle handle, std::span<PipelineBarrierCommand const> commands) noexcept
    {
        auto* vulkanContext = unwrap(context);
        auto* commandBuffer = unwrapCommandBuffer(context, handle);

        if (!isValid(commandBuffer))
        {
            return;
        }

        auto& barriers = vulkanContext->scratch.memoryBarrierScratch;
        barriers.clear();

        for (size_t i = 0ull; i < commands.size(); ++i)
        {
            VkImageMemoryBarrier2 barrier{};

            if (!createVkImageMemoryBarrier2(vulkanContext, commands[i], barrier))
            {
                // Only skip this one. The other images still need theirs, and the caller already considers them done.
                logError("Failed to create VkImageMemoryBarrier2 at index ", i);
                continue;
            }

            barriers.push_back(barrier);
        }

        if (barriers.empty())
        {
            return;
        }

        const VkDependencyInfo info{
            .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
            .dependencyFlags = {},
            .imageMemoryBarrierCount = static_cast<uint32_t>(barriers.size()),
            .pImageMemoryBarriers = barriers.data()
        };
        
        vkCmdPipelineBarrier2(commandBuffer->vkCommandBuffer, &info);
    }

    void cmdBufferBarrier(litl::RendererContext* context, CommandBufferHandle handle, BufferBarrierCommand const& command) noexcept
    {
        auto* vulkanContext = unwrap(context);
        auto* commandBuffer = unwrapCommandBuffer(context, handle);

        if (!isValid(commandBuffer))
        {
            return;
        }

        const auto* buffer = vulkanContext->resources.getBuffer(command.buffer);

        if (buffer == nullptr)
        {
            logError("Failed to issue cmdBufferBarrier - failed to retrieve buffer specified in command.");
            return;
        }

        const VkBufferMemoryBarrier2 barrier{
            .sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2,
            .srcStageMask = toVkPipelineStageFlag(command.sourceStage),
            .srcAccessMask = toVkAccessFlag(command.sourceAccess),
            .dstStageMask = toVkPipelineStageFlag(command.destStage),
            .dstAccessMask = toVkAccessFlag(command.destAccess),
            .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
            .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
            .buffer = buffer->vkBuffer,
            .offset = 0ull,
            .size = VK_WHOLE_SIZE
        };

        const VkDependencyInfo info{
            .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
            .dependencyFlags = {},
            .bufferMemoryBarrierCount = 1u,
            .pBufferMemoryBarriers = &barrier
        };

        vkCmdPipelineBarrier2(commandBuffer->vkCommandBuffer, &info);
    }

    void cmdClearImage(litl::RendererContext* context, CommandBufferHandle handle, ClearImageCommand const& command) noexcept
    {
        auto* vulkanContext = unwrap(context);
        auto* commandBuffer = unwrapCommandBuffer(context, handle);

        if (!isValid(commandBuffer))
        {
            return;
        }

        const VkClearColorValue clearColor = {
            {
                command.clearColor.r(),
                command.clearColor.g(),
                command.clearColor.b(),
                command.clearColor.a()
            }
        };

        const VkImageSubresourceRange range{
            .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
            .baseMipLevel = 0,
            .levelCount = 1,
            .baseArrayLayer = command.layer,
            .layerCount = command.layerCount,
        };

        TextureResource* targetTexture = vulkanContext->resources.getTexture(command.image);
        VkImage targetImage = VK_NULL_HANDLE;

        if (targetTexture != nullptr)
        {
            targetImage = targetTexture->vkImage;
        }
        else
        {
            // clear the current swap chain image
            targetImage = vulkanContext->swapChain.vkSwapChainImages[vulkanContext->swapChain.swapChainImageIndex];
        }

        vkCmdClearColorImage(
            commandBuffer->vkCommandBuffer,
            targetImage,
            toVkImageLayout(command.destLayout),
            &clearColor,
            1,
            &range);
    }

    void cmdSetViewportAndScissor(litl::RendererContext* context, CommandBufferHandle handle, SetViewportAndScissorCommand const& command) noexcept
    {
        auto* vulkanContext = unwrap(context);
        auto* commandBuffer = unwrapCommandBuffer(context, handle);

        if (!isValid(commandBuffer))
        {
            return;
        }

        if (command.setViewport.has_value())
        {
            // Note: incoming viewport regions are normalized so that the command caller does not need to track texture dimensions.
            const VkViewport viewport{
                .x = vulkanContext->drawInfo.targetTextureSize.width * command.setViewport->region.offset.x(),
                .y = vulkanContext->drawInfo.targetTextureSize.height * command.setViewport->region.offset.y(),
                .width = vulkanContext->drawInfo.targetTextureSize.width * command.setViewport->region.extents.x(),
                .height = vulkanContext->drawInfo.targetTextureSize.height * command.setViewport->region.extents.y(),
                .minDepth = command.setViewport->minDepth,
                .maxDepth = command.setViewport->maxDepth
            };

            vkCmdSetViewportWithCount(commandBuffer->vkCommandBuffer, 1, &viewport);
        }

        if (command.setScissor.has_value())
        {
            // Note: incoming scissor regions are normalized so that the command caller does not need to track texture dimensions.
            const VkRect2D scissorRegion{
                .offset = VkOffset2D {
                    .x = static_cast<int32_t>(vulkanContext->drawInfo.targetTextureSize.width * command.setScissor->region.offset.x()),
                    .y = static_cast<int32_t>(vulkanContext->drawInfo.targetTextureSize.height * command.setScissor->region.offset.y())
                },
                .extent = VkExtent2D {
                    .width = static_cast<uint32_t>(vulkanContext->drawInfo.targetTextureSize.width * command.setScissor->region.extents.x()),
                    .height = static_cast<uint32_t>(vulkanContext->drawInfo.targetTextureSize.height * command.setScissor->region.extents.y())
                }
            };

            vkCmdSetScissorWithCount(commandBuffer->vkCommandBuffer, 1, &scissorRegion);
        }
    }

    void cmdBindGraphicsPipeline(litl::RendererContext* context, CommandBufferHandle handle, GraphicsPipelineHandle graphicsPipelineHandle) noexcept
    {
        auto* vulkanContext = unwrap(context);
        auto* commandBuffer = unwrapCommandBuffer(context, handle);

        if (!isValid(commandBuffer))
        {
            return;
        }

        if (commandBuffer->boundGraphicsPipeline == graphicsPipelineHandle)
        {
            return;
        }

        GraphicsPipelineResource* prevPipeline = vulkanContext->resources.getGraphicsPipeline(commandBuffer->boundGraphicsPipeline);
        GraphicsPipelineResource* currPipeline = vulkanContext->resources.getGraphicsPipeline(graphicsPipelineHandle);

        if (currPipeline == nullptr)
        {
            logError("Invalid GraphicsPipelineHandle provided to cmdBindGraphicsPipeline");
            return;
        }

        vkCmdBindPipeline(commandBuffer->vkCommandBuffer, VkPipelineBindPoint::VK_PIPELINE_BIND_POINT_GRAPHICS, currPipeline->pipeline.vkPipeline);

        commandBuffer->boundGraphicsPipeline = graphicsPipelineHandle;
        commandBuffer->getDescriptorSetChangeTracker(PipelineBindType::Graphics).onPipelineLayoutChange((prevPipeline != nullptr ? &prevPipeline->pipeline : nullptr), currPipeline->pipeline);

        // Bind the texture table on the first bind for the command buffer.
        if (prevPipeline == nullptr)
        {
            const VkDescriptorSet textureTableDescriptorSet = vulkanContext->textureTable.getDescriptorSet(vulkanContext->renderInfo.frame.frameInFlightIndex);

            vkCmdBindDescriptorSets(
                commandBuffer->vkCommandBuffer,
                VkPipelineBindPoint::VK_PIPELINE_BIND_POINT_GRAPHICS,
                vulkanContext->textureTable.getPipelineLayout(),
                static_cast<uint32_t>(DescriptorSetIndex::PerFrame),
                1u,
                &textureTableDescriptorSet,
                0,
                nullptr);
        }
    }

    void cmdBindComputePipeline(litl::RendererContext* context, CommandBufferHandle handle, ComputePipelineHandle computePipelineHandle) noexcept
    {
        auto* vulkanContext = unwrap(context);
        auto* commandBuffer = unwrapCommandBuffer(context, handle);

        if (!isValid(commandBuffer))
        {
            return;
        }

        if (commandBuffer->boundComputePipeline == computePipelineHandle)
        {
            return;
        }

        ComputePipelineResource* prevPipeline = vulkanContext->resources.getComputePipeline(commandBuffer->boundComputePipeline);
        ComputePipelineResource* currPipeline = vulkanContext->resources.getComputePipeline(computePipelineHandle);

        if (currPipeline == nullptr)
        {
            logError("Invalid ComputePipelineHandle provided to cmdBindComputePipeline");
            return;
        }

        vkCmdBindPipeline(commandBuffer->vkCommandBuffer, VkPipelineBindPoint::VK_PIPELINE_BIND_POINT_COMPUTE, currPipeline->pipeline.vkPipeline);

        commandBuffer->boundComputePipeline = computePipelineHandle;
        commandBuffer->getDescriptorSetChangeTracker(PipelineBindType::Compute).onPipelineLayoutChange((prevPipeline != nullptr ? &prevPipeline->pipeline : nullptr), currPipeline->pipeline);

        // Bind the texture table on the first bind for the command buffer.
        if (prevPipeline == nullptr)
        {
            const VkDescriptorSet textureTableDescriptorSet = vulkanContext->textureTable.getDescriptorSet(vulkanContext->renderInfo.frame.frameInFlightIndex);

            vkCmdBindDescriptorSets(
                commandBuffer->vkCommandBuffer,
                VkPipelineBindPoint::VK_PIPELINE_BIND_POINT_COMPUTE,
                vulkanContext->textureTable.getPipelineLayout(),
                static_cast<uint32_t>(DescriptorSetIndex::PerFrame),
                1u,
                &textureTableDescriptorSet,
                0,
                nullptr);
        }
    }

    RendererResult cmdPushConstants(litl::RendererContext* context, CommandBufferHandle handle, ShaderStage shaderStage, std::span<std::byte const> data, PipelineBindType bindType) noexcept
    {
        if (data.size() > constants::MaxPushConstantSize)
        {
            return RendererResult::InvalidPushConstantSize;
        }

        auto* vulkanContext = unwrap(context);
        auto* commandBuffer = unwrapCommandBuffer(context, handle);

        if (!isValid(commandBuffer))
        {
            return RendererResult::InvalidCommandBufferHandle;
        }

        // Push with the layout of the pipeline that will consume the values. Every layout shares the same push constant range,
        // so in Vulkan terms any of them would do, but validation tracks the push against the layout it was recorded with.
        const BoundPipeline boundPipeline = getBoundPipeline(vulkanContext, commandBuffer, bindType);

        if (!boundPipeline.isValid())
        {
            return (bindType == PipelineBindType::Compute) ? RendererResult::NoBoundComputePipeline : RendererResult::NoBoundGraphicsPipeline;
        }

        vkCmdPushConstants(
            commandBuffer->vkCommandBuffer,
            boundPipeline.getPipelineLayout(),
            toVkShaderStageFlags(shaderStage),
            0,
            static_cast<uint32_t>(data.size()),
            data.data());

        return RendererResult::Success;
    }

    RendererResult cmdBindVertexBuffer(litl::RendererContext* context, CommandBufferHandle commandBufferHandle, BufferHandle bufferHandle, uint64_t offset, uint32_t firstBinding) noexcept
    {
        auto* vulkanContext = unwrap(context);
        auto* commandBuffer = unwrapCommandBuffer(context, commandBufferHandle);

        if (!isValid(commandBuffer))
        {
            return RendererResult::InvalidCommandBufferHandle;
        }

        auto* bufferResource = vulkanContext->resources.getBuffer(bufferHandle);

        if ((bufferResource == nullptr) || (bufferResource->vkBuffer == nullptr))
        {
            return RendererResult::InvalidBufferHandle;
        }

        vkCmdBindVertexBuffers(
            commandBuffer->vkCommandBuffer, 
            firstBinding, 
            1, 
            &bufferResource->vkBuffer, &offset);

        return RendererResult::Success;
    }

    RendererResult cmdBindVertexBuffers(litl::RendererContext* context, CommandBufferHandle commandBufferHandle, BufferHandle* bufferHandles, uint64_t* offsets, uint32_t count, uint32_t firstBinding) noexcept
    {
        if (bufferHandles == nullptr)
        {
            return RendererResult::NullSource;
        }

        auto* vulkanContext = unwrap(context);
        auto* commandBuffer = unwrapCommandBuffer(context, commandBufferHandle);

        if (!isValid(commandBuffer))
        {
            return RendererResult::InvalidCommandBufferHandle;
        }

        std::vector<VkBuffer> buffers;
        buffers.reserve(count);

        for (auto i = 0; i < count; ++i)
        {
            auto* resource = vulkanContext->resources.getBuffer(bufferHandles[i]);

            if ((resource == nullptr) || (resource->vkBuffer == VK_NULL_HANDLE))
            {
                return RendererResult::InvalidBufferHandle;
            }

            buffers.push_back(resource->vkBuffer);
        }

        vkCmdBindVertexBuffers(
            commandBuffer->vkCommandBuffer, 
            firstBinding,
            count, 
            buffers.data(), 
            offsets);

        return RendererResult::Success;
    }

    RendererResult cmdBindIndexBuffer(litl::RendererContext* context, CommandBufferHandle commandBufferHandle, BufferHandle bufferHandle, IndexType indexType) noexcept
    {
        auto* vulkanContext = unwrap(context);
        auto* commandBuffer = unwrapCommandBuffer(context, commandBufferHandle);

        if (!isValid(commandBuffer))
        {
            return RendererResult::InvalidCommandBufferHandle;
        }

        auto* bufferResource = vulkanContext->resources.getBuffer(bufferHandle);

        if ((bufferResource == nullptr) || (bufferResource->vkBuffer == nullptr))
        {
            return RendererResult::InvalidBufferHandle;
        }

        vkCmdBindIndexBuffer(
            commandBuffer->vkCommandBuffer, 
            bufferResource->vkBuffer, 
            0, 
            toVkIndexType(indexType));

        return RendererResult::Success;
    }

    RendererResult cmdBindBuffer(litl::RendererContext* context, CommandBufferHandle commandBufferHandle, BufferHandle bufferHandle, StringId key, uint64_t offset, uint64_t range, PipelineBindType bindType) noexcept
    {
        auto* vulkanContext = unwrap(context);
        auto* commandBuffer = unwrapCommandBuffer(context, commandBufferHandle);

        if (!isValid(commandBuffer))
        {
            return RendererResult::InvalidCommandBufferHandle;
        }

        auto boundPipeline = getBoundPipeline(vulkanContext, commandBuffer, bindType);

        if (!boundPipeline.isValid())
        {
            return RendererResult::InvalidBoundPipelineForBindType;
        }

        auto* bufferResource = vulkanContext->resources.getBuffer(bufferHandle);

        if ((bufferResource == nullptr) || (bufferResource->vkBuffer == VK_NULL_HANDLE))
        {
            return RendererResult::InvalidBufferHandle;
        }

        auto* bindingResource = boundPipeline.getResourceBinding(key);

        if (bindingResource == nullptr)
        {
            return RendererResult::InvalidPipelineResourceKey;
        }

        // Defer the change to the next draw command
        commandBuffer->getDescriptorSetChangeTracker(bindType).addChange(
            bindingResource->binding,
            bindingResource->set,
            toVkDescriptorType(bindingResource->type),
            VkDescriptorBufferInfo{
                .buffer = bufferResource->vkBuffer,
                .offset = offset,
                .range = range
            });

        return RendererResult::Success;
    }

    RendererResult cmdBufferUpload(litl::RendererContext* context, CommandBufferHandle commandBufferHandle, std::span<std::byte const> source, BufferHandle destBufferHandle, uint64_t sourceOffset, uint64_t destOffset) noexcept
    {
        auto* vulkanContext = unwrap(context);
        auto* commandBuffer = unwrapCommandBuffer(context, commandBufferHandle);

        if (!isValid(commandBuffer))
        {
            return RendererResult::InvalidCommandBufferHandle;
        }

        auto* destBuffer = vulkanContext->resources.getBuffer(destBufferHandle);

        if (destBuffer == nullptr)
        {
            return RendererResult::InvalidBufferHandle;
        }

        auto& frameSync = vulkanContext->getCurrFrameSyncInfo();

        // Source -> Staging
        auto stagingIndex = frameSync.stagingBufferArena->copyIntoStaging(
            source, 
            sourceOffset,
            source.size_bytes() - sourceOffset,
            4ull);

        if (!stagingIndex.has_value())
        {
            return RendererResult::MemoryCopyFailed;
        }

        // Staging -> Destination
        const bool result = frameSync.stagingBufferArena->copyIntoDestination(
            commandBuffer, 
            stagingIndex.value(),
            destBuffer, 
            destOffset);

        if (!result)
        {
            return RendererResult::MemoryCopyFailed;
        }

        return RendererResult::Success;
    }

    RendererResult cmdBufferFlush(litl::RendererContext* context, CommandBufferHandle commandBufferHandle) noexcept
    {
        auto* vulkanContext = unwrap(context);
        auto* commandBuffer = unwrapCommandBuffer(context, commandBufferHandle);

        if (!isValid(commandBuffer))
        {
            return RendererResult::InvalidCommandBufferHandle;
        }

        vulkanContext->getCurrFrameSyncInfo().stagingBufferArena->flushBuffers(commandBuffer);

        return RendererResult::Success;
    }

    namespace
    {
        [[nodiscard]] VkImageView selectBindingView(TextureResource const& texture, TextureBindingView const& view) noexcept
        {
            switch (view.kind)
            {
            case TextureViewKind::Default:
                
                return texture.getSampledView();

            case TextureViewKind::MipStorage:
            {
                // Per-mip views only exist for multi-mip storage textures. A single-mip texture uses its default view.
                if (texture.mipViews.empty() && (view.index == 0u))
                {
                    return texture.vkImageView;
                }
                else if (view.index < texture.mipViews.size())
                {
                    return texture.mipViews[view.index];
                }
                else
                {
                    logError("cmdBindTexture invoked with TextureBindingView with kind = MipStorage whose .index exceeds the mipViews count.");
                    return VK_NULL_HANDLE;
                }
            }

            case TextureViewKind::MipSampled:
            {
                if (view.index < texture.mipViews.size())
                {
                    return texture.mipViews[view.index];
                }
                else if ((view.index == 0u) && (texture.descriptor.mipLevels == 1u))
                {
                    return texture.getSampledView();
                }
                else
                {
                    logError("cmdBindTexture invoked with TextureBindingView with kind = MipSampled and an .index of ", view.index, ", which the texture has no view for. Does it have Storage usage?");
                    return VK_NULL_HANDLE;
                }
            }

            default:
                logError("Unhandled TextureViewKind ", static_cast<uint32_t>(view.kind));
                return VK_NULL_HANDLE;
            }
        }
    }

    RendererResult cmdBindTexture(litl::RendererContext* context, CommandBufferHandle commandBufferHandle, TextureResourceHandle textureHandle, StringId textureId, TextureBindingView view, PipelineBindType bindType) noexcept
    {
        auto* vulkanContext = unwrap(context);
        auto* commandBuffer = unwrapCommandBuffer(context, commandBufferHandle);

        if (!isValid(commandBuffer))
        {
            return RendererResult::InvalidCommandBufferHandle;
        }

        auto boundPipeline = getBoundPipeline(vulkanContext, commandBuffer, bindType);

        if (!boundPipeline.isValid())
        {
            return RendererResult::InvalidBoundPipelineForBindType;
        }

        auto* textureResource = vulkanContext->resources.getTexture(textureHandle);

        if ((textureResource == nullptr) || (textureResource->vkImage == VK_NULL_HANDLE))
        {
            return RendererResult::InvalidTextureHandle;
        }

        auto* bindingResource = boundPipeline.getResourceBinding(textureId);

        if (bindingResource == nullptr)
        {
            return RendererResult::InvalidPipelineResourceKey;
        }

        const VkDescriptorImageInfo descriptorImageInfo{
                .sampler = VK_NULL_HANDLE,
                .imageView = selectBindingView(*textureResource, view),
                .imageLayout = toVkImageLayout(view.layout)
        };

        if (descriptorImageInfo.imageView == VK_NULL_HANDLE)
        {
            return RendererResult::InvalidTextureBindingView;
        }

        if (bindingResource->type == ShaderResourceType::SampledImage)
        {
            if ((view.kind != TextureViewKind::Default) && (view.kind != TextureViewKind::MipSampled))
            {
                logError("Invalid TextureViewKind of ", static_cast<uint32_t>(view.kind), " provided for texture resource of type SampledImage. Expected kind of Default or MipSampled.");
                return RendererResult::InvalidTextureViewKind;
            }
            
            if ((descriptorImageInfo.imageLayout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) && (descriptorImageInfo.imageLayout != VK_IMAGE_LAYOUT_GENERAL))
            {
                logError("Invalid image layout of ", static_cast<uint32_t>(descriptorImageInfo.imageLayout), " provided for texture resource of type SampledImage. Expected ShaderReadOnly or General.");
                return RendererResult::InvalidTextureLayout;
            }
        }
        else if (bindingResource->type == ShaderResourceType::StorageImage)
        {
            if (view.kind == TextureViewKind::Default)
            {
                // A storage view must cover exactly one mip, so Default is only valid for single-mip textures.
                if (textureResource->descriptor.mipLevels > 1u)
                {
                    logError("Invalid TextureViewKind provided for texture resource of type StorageImage. Provided kind of Default, but when using Default the mip levels must be 1.");
                    return RendererResult::InvalidTextureViewKind;
                }
            }
            else if (view.kind != TextureViewKind::MipStorage)
            {
                logError("Invalid TextureViewKind of ", static_cast<uint32_t>(view.kind), " provided for texture resource of type StorageImage.Expected kind of MipStorage(or Default if mip levels == 1).");
                return RendererResult::InvalidTextureViewKind;
            }

            if ((descriptorImageInfo.imageLayout != VK_IMAGE_LAYOUT_GENERAL))
            {
                logError("Invalid image layout of ", static_cast<uint32_t>(descriptorImageInfo.imageLayout), " provided for texture resource of type StorageImage.Expected General.");
                return RendererResult::InvalidTextureLayout;
            }
        }

        // Defer the change to the next draw command
        commandBuffer->getDescriptorSetChangeTracker(bindType).addChange(
            bindingResource->binding,
            bindingResource->set,
            toVkDescriptorType(bindingResource->type),
            descriptorImageInfo);            

        return RendererResult::Success;
    }

    RendererResult cmdBindSampler(litl::RendererContext* context, CommandBufferHandle commandBufferHandle, SamplerHandle samplerHandle, StringId samplerId, PipelineBindType bindType) noexcept
    {
        auto* vulkanContext = unwrap(context);
        auto* commandBuffer = unwrapCommandBuffer(context, commandBufferHandle);

        if (!isValid(commandBuffer))
        {
            return RendererResult::InvalidCommandBufferHandle;
        }

        auto boundPipeline = getBoundPipeline(vulkanContext, commandBuffer, bindType);

        if (!boundPipeline.isValid())
        {
            return RendererResult::InvalidBoundPipelineForBindType;
        }

        auto* samplerResource = vulkanContext->resources.getSampler(samplerHandle);

        if ((samplerResource == nullptr) || (samplerResource->vkSampler == VK_NULL_HANDLE))
        {
            return RendererResult::InvalidSamplerHandle;
        }

        auto* bindingResource = boundPipeline.getResourceBinding(samplerId);

        if (bindingResource == nullptr)
        {
            return RendererResult::InvalidPipelineResourceKey;
        }

        // Defer the change to the next draw command
        commandBuffer->getDescriptorSetChangeTracker(bindType).addChange(
            bindingResource->binding,
            bindingResource->set,
            toVkDescriptorType(bindingResource->type),
            VkDescriptorImageInfo{
                .sampler = samplerResource->vkSampler,
                .imageView = VK_NULL_HANDLE,
                .imageLayout = VK_IMAGE_LAYOUT_UNDEFINED
            });

        return RendererResult::Success;
    }

    RendererResult cmdTextureUpload(litl::RendererContext* context, CommandBufferHandle commandBufferHandle, std::span<std::byte const> source, std::span<TextureUploadRegion const> regions, TextureResourceHandle destTextureHandle) noexcept
    {
        auto* vulkanContext = unwrap(context);
        auto* commandBuffer = unwrapCommandBuffer(context, commandBufferHandle);

        if (!isValid(commandBuffer))
        {
            return RendererResult::InvalidCommandBufferHandle;
        }

        auto* destTexture = vulkanContext->resources.getTexture(destTextureHandle);

        if (destTexture == nullptr)
        {
            return RendererResult::InvalidTextureHandle;
        }

        std::vector<TextureUploadRegion> defaultRegions;

        if (regions.empty())
        {
            buildTightlyPackedUploadRegions(destTexture->descriptor, defaultRegions);
            regions = defaultRegions;
        }

        std::vector<StagingTextureIndex> stagingIndices;
        stagingIndices.reserve(regions.size());

        auto& frameSync = vulkanContext->getCurrFrameSyncInfo();
        const uint64_t copyAlignment = dataFormatBufferCopyAlignment(destTexture->descriptor.format);

        for (auto& region : regions)
        {
            // Source -> Staging
            auto stagingIndex = frameSync.stagingTextureArena->copyIntoStaging(
                source, 
                region.sourceOffset, 
                imageLevelBytes(destTexture->descriptor.format, region.width, region.height, region.depth), 
                copyAlignment);

            if (!stagingIndex.has_value())
            {
                return RendererResult::MemoryCopyFailed;
            }

            stagingIndices.push_back(stagingIndex.value());
        }

        // Staging -> Destination
        const bool result = frameSync.stagingTextureArena->copyIntoDestination(
            commandBuffer,
            stagingIndices,
            regions,
            destTexture);

        if (!result)
        {
            return RendererResult::MemoryCopyFailed;
        }

        return RendererResult::Success;
    }

    void cmdDraw(litl::RendererContext* context, CommandBufferHandle commandBufferHandle, uint32_t vertexCount, uint32_t instanceCount, uint32_t firstVertex, uint32_t firstInstance) noexcept
    {
        auto* vulkanContext = unwrap(context);
        auto* commandBuffer = unwrapCommandBuffer(context, commandBufferHandle);

        if (!isValid(commandBuffer))
        {
            return;
        }

        GraphicsPipelineResource* graphicsPipeline = vulkanContext->resources.getGraphicsPipeline(commandBuffer->boundGraphicsPipeline);

        LITL_ASSERT_MSG((graphicsPipeline != nullptr), "cmdDraw called without a bound Graphics Pipeline", );

        commandBuffer->getDescriptorSetChangeTracker(PipelineBindType::Graphics).flushChanges(
            *vulkanContext,
            commandBuffer->vkCommandBuffer,
            graphicsPipeline->pipeline,
            true);

        vkCmdDraw(
            commandBuffer->vkCommandBuffer,
            vertexCount,
            instanceCount,
            firstVertex,
            firstInstance);
    }

    void cmdDrawIndexed(litl::RendererContext* context, CommandBufferHandle commandBufferHandle, uint32_t indexCount, uint32_t instanceCount, uint32_t firstIndex, int32_t vertexOffset, uint32_t firstInstance) noexcept
    {
        auto* vulkanContext = unwrap(context);
        auto* commandBuffer = unwrapCommandBuffer(context, commandBufferHandle);

        if (!isValid(commandBuffer))
        {
            return;
        }

        GraphicsPipelineResource* graphicsPipeline = vulkanContext->resources.getGraphicsPipeline(commandBuffer->boundGraphicsPipeline);

        LITL_ASSERT_MSG((graphicsPipeline != nullptr), "cmdDrawIndexed called without a bound Graphics Pipeline", );

        commandBuffer->getDescriptorSetChangeTracker(PipelineBindType::Graphics).flushChanges(
            *vulkanContext,
            commandBuffer->vkCommandBuffer,
            graphicsPipeline->pipeline,
            true);

        vkCmdDrawIndexed(
            commandBuffer->vkCommandBuffer,
            indexCount,
            instanceCount,
            firstIndex,
            vertexOffset,
            firstInstance);
    }

    void cmdSetDepthBias(litl::RendererContext* context, CommandBufferHandle commandBufferHandle, float constantFactor, float biasClamp, float biasSlope) noexcept
    {
        auto* vulkanContext = unwrap(context);
        auto* commandBuffer = unwrapCommandBuffer(context, commandBufferHandle);

        if (!isValid(commandBuffer))
        {
            return;
        }

        vkCmdSetDepthBias(commandBuffer->vkCommandBuffer, constantFactor, biasClamp, biasSlope);
    }

    void cmdDispatch(litl::RendererContext* context, CommandBufferHandle handle, uint32_t groupCountX, uint32_t groupCountY, uint32_t groupCountZ) noexcept
    {
        auto* vulkanContext = unwrap(context);
        auto* commandBuffer = unwrapCommandBuffer(context, handle);

        if (!isValid(commandBuffer))
        {
            return;
        }

        ComputePipelineResource* computePipeline = vulkanContext->resources.getComputePipeline(commandBuffer->boundComputePipeline);

        LITL_ASSERT_MSG((computePipeline != nullptr), "cmdDispatch called without a bound Compute Pipeline", );

        commandBuffer->getDescriptorSetChangeTracker(PipelineBindType::Compute).flushChanges(
            *vulkanContext,
            commandBuffer->vkCommandBuffer,
            computePipeline->pipeline,
            false);         // isGraphics = false: push descriptors and sets go to the compute bind point

        vkCmdDispatch(commandBuffer->vkCommandBuffer, groupCountX, groupCountY, groupCountZ);
    }
}