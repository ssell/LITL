#ifndef LITL_VULKAN_RENDERER_CONTEXT_H__
#define LITL_VULKAN_RENDERER_CONTEXT_H__

#include <cstdint>
#include <memory>
#include <vector>

#include "litl-renderer/renderer.hpp"
#include "litl-renderer-vulkan/common.hpp"
#include "litl-renderer-vulkan/resourceManager.hpp"
#include "litl-renderer-vulkan/resources/utility/stagingBuffer.hpp"
#include "litl-renderer-vulkan/resources/utility/stagingTexture.hpp"
#include "litl-renderer-vulkan/resources/utility/descriptorSetAllocator.hpp"
#include "litl-renderer-vulkan/resources/utility/destructionQueue.hpp"
#include "litl-renderer-vulkan/resources/utility/textureTable.hpp"
#include "litl-renderer-vulkan/resources/utility/samplerArray.hpp"
#include "litl-renderer-vulkan/resources/utility/timestampQueryPool.hpp"

namespace litl
{
    class Window;

    namespace vulkan
    {
        struct WindowInfo
        {
            /// <summary>
            /// The abstract window to which we are rendering.
            /// </summary>
            Window* window;

            /// <summary>
            /// Has the window been resized.
            /// </summary>
            bool wasResized;
        };

        struct DeviceInfo
        {
            /// <summary>
            /// Connection to the Vulkan library.
            /// </summary>
            VkInstance vkInstance = VK_NULL_HANDLE;

            /// <summary>
            /// Forwards validation layer messages to the logger. Debug builds only.
            /// </summary>
            VkDebugUtilsMessengerEXT vkDebugMessenger = VK_NULL_HANDLE;

            /// <summary>
            /// A specific physical device (GPU).
            /// </summary>
            VkPhysicalDevice vkPhysicalDevice = VK_NULL_HANDLE;

            /// <summary>
            /// Logical interface to the physical device.
            /// </summary>
            VkDevice vkDevice = VK_NULL_HANDLE;

            /// <summary>
            /// Memory allocator used by buffers and textures.
            /// </summary>
            VmaAllocator vmaAllocator = VK_NULL_HANDLE;

            /// <summary>
            /// The window surface on which to render.
            /// </summary>
            VkSurfaceKHR vkSurface = VK_NULL_HANDLE;

            /// <summary>
            /// Command buffer pool for long-lived buffers.
            /// </summary>
            VkCommandPool vkCommandPool = VK_NULL_HANDLE;

            /// <summary>
            /// Command buffer pool for short-lived, single-submission buffers.
            /// </summary>
            VkCommandPool vkCommandPoolTransient = VK_NULL_HANDLE;

            /// <summary>
            /// The graphics command queue.
            /// </summary>
            VkQueue vkGraphicsQueue = VK_NULL_HANDLE;

            /// <summary>
            /// The graphics queue index.
            /// </summary>
            uint32_t graphicsQueueIndex = 0u;

            /// <summary>
            /// The present command queue.
            /// </summary>
            VkQueue vkPresentQueue = VK_NULL_HANDLE;

            /// <summary>
            /// The present queue index.
            /// </summary>
            uint32_t presentQueueIndex = 0u;

            /// <summary>
            /// The transfer command queue.
            /// </summary>
            VkQueue vkTransferQueue = VK_NULL_HANDLE;

            /// <summary>
            /// The transfer queue index.
            /// </summary>
            uint32_t transferQueueIndex = 0u;

            /// <summary>
            /// Pipeline cache objects allow the result of pipeline construction to be reused between pipelines and between runs of an application.
            /// </summary>
            VkPipelineCache vkPipelineCache = VK_NULL_HANDLE;

            /// <summary>
            /// The optimum physical device supported depth-stencil format.
            /// </summary>
            VkFormat vkDepthStencilFormat = VK_FORMAT_UNDEFINED;

            /// <summary>
            /// Specifies the maximum number of various resource descriptors that can be included in a pipeline layout when using the update-after-bind feature.
            /// </summary>
            VkPhysicalDeviceDescriptorIndexingProperties vkIndexingProperties{};

            /// <summary>
            /// The max between the per-descriptor set and per-shader stage bound sample image limits.
            /// </summary>
            uint32_t texture2DTableCapacity = 0u;

            uint32_t texture2DArrayTableCapacity = 0u;

            uint32_t texture2DCubeTableCapacity = 0u;

            /// <summary>
            /// Max sampler anisotropy value.
            /// </summary>
            float maxAnisotropy = 16.0f;

            /// <summary>
            /// Nanoseconds per timestamp tick (VkPhysicalDeviceLimits::timestampPeriod).
            /// </summary>
            float timestampPeriod = 1.0f;

            /// <summary>
            /// Meaningful bits in a graphics queue timestamp (VkQueueFamilyProperties::timestampValidBits). 0 means timestamps are not supported.
            /// </summary>
            uint32_t timestampValidBits = 0u;

            /// <summary>
            /// Returns the maximum runtime array capacity that can be used for UAB (Update After Binding) descriptor sets.
            /// </summary>
            /// <param name="type"></param>
            /// <returns></returns>
            [[nodiscard]] uint32_t getUabRuntimeArrayCapacityFor(ShaderResourceType type) const noexcept;
        };

        struct SwapChainInfo
        {
            /// <summary>
            /// Our swap chain.
            /// </summary>
            VkSwapchainKHR vkSwapChain = VK_NULL_HANDLE;

            /// <summary>
            /// The format of the swap chain color images.
            /// </summary>
            VkFormat vkSwapChainImageFormat = VK_FORMAT_UNDEFINED;

            /// <summary>
            /// The size of the swap chain images.
            /// </summary>
            VkExtent2D vkSwapChainExtent;

            /// <summary>
            /// The currently secured swapchain image index.
            /// </summary>
            uint32_t swapChainImageIndex = 0u;

            /// <summary>
            /// The color images in the swap chain.
            /// </summary>
            std::vector<VkImage> vkSwapChainImages;

            /// <summary>
            /// The views into the swap chain images.
            /// </summary>
            std::vector<VkImageView> vkSwapChainImageViews;
        };

        /// <summary>
        /// For syncing an entire frame.
        /// </summary>
        struct PerFrameSyncInfo
        {
            /// <summary>
            /// Shared command buffer for the frame.
            /// </summary>
            CommandBufferHandle commandBuffer{};

            /// <summary>
            /// Fence to signal the end of rendering.
            /// </summary>
            VkFence renderFence = VK_NULL_HANDLE;

            /// <summary>
            /// Semaphore to signal the end of presentation.
            /// </summary>
            VkSemaphore presentCompleteSemaphore = VK_NULL_HANDLE;

            /// <summary>
            /// Queue of items that are deferred to be destroyed.
            /// Note: this is stored in an unique_ptr since PerFrameSyncInfo is itself stored in a vector.
            /// </summary>
            std::unique_ptr<DestructionQueue> destructionQueue;

            /// <summary>
            /// Holds both fixed and temporary staging buffers for GPU uploads.
            /// Cleared out at the start of each frame.
            /// 
            /// Note: this is stored in an unique_ptr since PerFrameSyncInfo is itself stored in a vector.
            /// </summary>
            std::unique_ptr<StagingBuffer> stagingBufferArena;

            /// <summary>
            /// Holds temporary staging textures for GPU uploads.
            /// Cleared out at the start of each frame.
            /// 
            /// Note: this is stored in an unique_ptr since PerFrameSyncInfo is itself stored in a vector.
            /// </summary>
            std::unique_ptr<StagingTexture> stagingTextureArena;
            
            /// <summary>
            /// Holds the per-frame descriptor set allocator (collection of pools).
            /// Note: this is stored in an unique_ptr since PerFrameSyncInfo is itself stored in a vector.
            /// </summary>
            std::unique_ptr<DescriptorSetAllocator> descriptorSetAllocator;

            /// <summary>
            /// The swapchain depth texture for each frame.
            /// </summary>
            TextureResourceHandle depthTexture;

            /// <summary>
            /// GPU timestamp queries recorded into this frame's command buffer.
            /// Note: this is stored in an unique_ptr since PerFrameSyncInfo is itself stored in a vector.
            /// </summary>
            std::unique_ptr<TimestampQueryPool> timestampQueries;
        };

        /// <summary>
        /// For syncing an individual image.
        /// </summary>
        struct PerImageSyncInfo
        {
            VkSemaphore renderCompleteSemaphore = VK_NULL_HANDLE;
        };

        /// <summary>
        /// Information about the current draw command(s).
        /// Populated whenever cmdBeginRender is called.
        /// </summary>
        struct DrawInfo
        {
            VkExtent2D targetTextureSize = { 0, 0 };
            VkFormat depthFormat = VkFormat::VK_FORMAT_UNDEFINED;
            VkFormat stencilFormat = VkFormat::VK_FORMAT_UNDEFINED;
        };

        /// <summary>
        /// For syncing.
        /// </summary>
        struct RenderInfo
        {
            /// <summary>
            /// Frame-specific data.
            /// </summary>
            FrameData frame{};

            /// <summary>
            /// Are we between beginRender and endRender of a frame?
            /// </summary>
            bool isRecording{ false };

            /// <summary>
            /// Indexed by FrameInfo::frameInFlight
            /// </summary>
            std::vector<PerFrameSyncInfo> frameSyncInfo;

            /// <summary>
            /// Indexed by the swapchain image index.
            /// </summary>
            std::vector<PerImageSyncInfo> imageSyncInfo;

            /// <summary>
            /// The most recently read back GPU timings, and the frame they were recorded on (see getGpuTimings).
            /// </summary>
            std::vector<GpuScopeTiming> gpuTimings;
            uint32_t gpuTimingsFrameCount{ 0u };
        };

        /// <summary>
        /// Reusable containers for various operations.
        /// </summary>
        struct ScratchContainers
        {
            std::vector<VkImageMemoryBarrier2> memoryBarrierScratch;
        };

        struct RendererContext
        {
            RendererConfiguration config{};
            WindowInfo window{};
            DeviceInfo device{};
            SwapChainInfo swapChain{};
            RenderInfo renderInfo{};
            DrawInfo drawInfo{};
            ResourceManager resources{};
            TextureTable textureTable{};
            SamplerArray samplerArray{};
            ScratchContainers scratch{};

            [[nodiscard]] PerFrameSyncInfo& getCurrFrameSyncInfo() noexcept;
            [[nodiscard]] PerFrameSyncInfo& getPrevFrameSyncInfo() noexcept;
            [[nodiscard]] PerImageSyncInfo& getCurrImageSyncInfo() noexcept;

            /// <summary>
            /// The queue for resources that are no longer needed, but that the GPU can still be using.
            /// It is processed after the last frame that can have used them is done.
            /// </summary>
            [[nodiscard]] DestructionQueue& getDestructionQueue() noexcept;
            [[nodiscard]] TextureResourceHandle getCurrFrameDepthTexture() noexcept;
            [[nodiscard]] TextureResourceHandle getPrevFrameDepthTexture() noexcept;
        };

        static RendererContext* unwrap(litl::RendererContext* opaqueContext) noexcept
        {
            return reinterpret_cast<RendererContext*>(opaqueContext);
        }

        static litl::RendererContext* wrap(RendererContext* concreteContext) noexcept
        {
            return reinterpret_cast<litl::RendererContext*>(concreteContext);
        }
    }
}

#endif