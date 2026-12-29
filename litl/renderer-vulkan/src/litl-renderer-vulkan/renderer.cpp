#include <array>
#include <cstring>
#include <format>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <vector>

#include "litl-core/debug.hpp"
#include "litl-core/assert.hpp"
#include "litl-core/logging/logging.hpp"
#include "litl-core/math.hpp"
#include "litl-platform/window/window.hpp"
#include "litl-renderer-vulkan/common.hpp"
#include "litl-renderer-vulkan/renderer.hpp"
#include "litl-renderer-vulkan/queueFamily.hpp"
#include "litl-renderer-vulkan/swapChainSupport.hpp"
#include "litl-renderer-vulkan/requiredFeatures.hpp"
#include "litl-renderer-vulkan/platformSpecific.hpp"

namespace litl
{
    /// <summary>
    /// Defined in integration.hpp and used by the RenderManager in litl-engine
    /// </summary>
    litl::Renderer* createVulkanRenderer(Window* pWindow, RendererConfiguration const& rendererDescriptor) noexcept
    {
        LITL_FATAL_ASSERT_MSG(pWindow != nullptr, "Attempting to create Vulkan Renderer with a null Window");

        vulkan::RendererContext* vulkanContext = new(std::nothrow) vulkan::RendererContext();

        if (vulkanContext == nullptr)
        {
            logError("Failed to allocate Vulkan Renderer Context");
            return nullptr;
        }

        vulkanContext->config = rendererDescriptor;
        vulkanContext->window.window = pWindow;
        vulkanContext->renderInfo.frame.framesInFlight = clamp(rendererDescriptor.framesInFlight, 1u, constants::MaxFramesInFlight);

        return new litl::Renderer(&litl::vulkan::VulkanRendererOps, vulkan::wrap(vulkanContext));
    }

    void destroyVulkanRenderer(Renderer* renderer) noexcept
    {
        if (renderer != nullptr)
        {
            delete renderer;
        }
    }
}

namespace litl::vulkan
{
    // -------------------------------------------------------------------------------------
    // Required Features
    // -------------------------------------------------------------------------------------

    static constexpr auto ValidationLayerKhronos = "VK_LAYER_KHRONOS_validation";

    /// <summary>
    /// Validation layers are intermediate layers mainly used for debug purposes.
    /// Vulkan by default does very little error checking. Validation layers are
    /// ways to implement layer checking, profiling, etc.
    /// </summary>
    static const std::array<const char*, 1> RequiredValidationLayers = {
        ValidationLayerKhronos                       // All-in-one replacement of multiple older layers (such as VK_LAYER_LUNARG_standard_validation)
    };

    /// <summary>
    /// Extensions required by our renderer.
    /// </summary>
    static const std::vector<const char*> RequiredDeviceExtensions = {
        VK_KHR_SWAPCHAIN_EXTENSION_NAME,
        VK_EXT_EXTENDED_DYNAMIC_STATE_3_EXTENSION_NAME      // dynamic rendering to allow null viewport in graphics pipeline, etc.
    };


    // -------------------------------------------------------------------------------------
    // Creation
    // -------------------------------------------------------------------------------------

    bool verifyValidationLayers() noexcept;
    bool initializeVolk() noexcept;
    bool createInstance(RendererContext& context) noexcept;
    bool createWindowSurface(RendererContext& context) noexcept;
    bool selectPhysicalDevice(RendererContext& context) noexcept;
    bool createLogicalDevice(RendererContext& context) noexcept;
    bool createMemoryAllocator(RendererContext& context) noexcept;
    bool createPipelineCache(RendererContext& context) noexcept;
    bool createGlobalResources(RendererContext& context) noexcept;
    bool createSwapChain(RendererContext& context, VkSwapchainKHR oldSwapchain) noexcept;
    bool createCommandPool(RendererContext& context) noexcept;
    bool createFrameSyncObjects(RendererContext& context) noexcept;
    bool createFrameDepthTextures(RendererContext& context, uint32_t count) noexcept;
    bool createImageSyncObjects(RendererContext& context) noexcept;

    bool build(litl::RendererContext* context) noexcept
    {
        auto* vulkanContext = unwrap(context);

        LITL_ASSERT_MSG(vulkanContext->window.window != nullptr, "Vulkan Renderer requires a non-null Window. Headless rendering not yet supported.", false);

        if (!initializeVolk())
        {
            logError("Vulkan Renderer failed to initialize Volk");
            return false;
        }

        if (!verifyValidationLayers())
        {
            logError("Vulkan Renderer failed to verify validation layers.");
            return false;
        }

        if (!createInstance(*vulkanContext))
        {
            logError("Vulkan Renderer failed to create VkInstance.");
            return false;
        }

        if (!createWindowSurface(*vulkanContext))
        {
            logError("Vulkan Renderer failed to create window surface.");
            return false;
        }

        if (!selectPhysicalDevice(*vulkanContext))
        {
            logError("Vulkan Renderer failed to select physical device.");
            return false;
        }

        if (!createLogicalDevice(*vulkanContext))
        {
            logError("Vulkan Renderer failed to create logical device.");
            return false;
        }

        if (!createMemoryAllocator(*vulkanContext))
        {
            logError("Vulkan Renderer failed to create memory allocator.");
            return false;
        }

        if (!createPipelineCache(*vulkanContext))
        {
            logError("Vulkan Renderer failed to create pipeline cache.");
            return false;
        }

        if (!createGlobalResources(*vulkanContext))
        {
            logError("Vulkan Renderer failed to create global resources.");
            return false;
        }

        if (!createSwapChain(*vulkanContext, VK_NULL_HANDLE))
        {
            logError("Vulkan Renderer failed to create swapchain(s).");
            return false;
        }

        if (!createCommandPool(*vulkanContext))
        {
            logError("Vulkan Renderer failed to create command pool(s).");
            return false;
        }

        if (!createFrameSyncObjects(*vulkanContext))
        {
            logError("Vulkan Renderer failed to create sync object(s).");
            return false;
        }

        if (!createFrameDepthTextures(*vulkanContext, 0u))
        {
            logError("Vulkan Renderer failed to depth texture(s).");
            return false;
        }

        if (!createImageSyncObjects(*vulkanContext))
        {
            logError("Vulkan Renderer failed to create image sync object(s).");
            return false;
        }

        return true;
    }

    /// <summary>
    /// Initializes Volk.
    /// 
    /// Volk is a meta-loader for Vulkan that bypasses the default loader's trampoline functions.
    /// 
    /// When you call something like vkCmdDraw, you're not calling the driver directly. 
    /// You're calling into the loader, which dispatches through a trampoline that figures out 
    /// which ICD (Installable Client Driver) and which device the call belongs to, then forwards it. 
    /// For functions called millions of times per frame, that indirection adds up.
    /// 
    /// Volk solves this by loading Vulkan dynamically at runtime and resolving function pointers directly 
    /// from the driver, skipping the trampoline entirely.
    /// </summary>
    /// <returns></returns>
    bool initializeVolk() noexcept
    {
        // must be called before any vulkan call
        const VkResult result = volkInitialize();

        if (result != VK_SUCCESS)
        {
            logError("Failed to initialize Volk with result ", result);
            return false;
        }

        return true;
    }

    /// <summary>
    /// Ensures all required validation layers are present.
    /// </summary>
    /// <returns></returns>
    bool verifyValidationLayers() noexcept
    {
        if constexpr (LITL_DEBUG)
        {
            // See: https://docs.vulkan.org/tutorial/latest/03_Drawing_a_triangle/00_Setup/02_Validation_layers.html
            uint32_t layerCount;
            vkEnumerateInstanceLayerProperties(&layerCount, nullptr);

            std::vector<VkLayerProperties> availableLayers(layerCount);
            vkEnumerateInstanceLayerProperties(&layerCount, availableLayers.data());

            for (uint32_t i = 0; i < RequiredValidationLayers.size(); ++i)
            {
                bool layerFound = false;

                for (uint32_t j = 0; j < layerCount; ++j)
                {
                    if (std::strcmp(RequiredValidationLayers[i], availableLayers[j].layerName) == 0)
                    {
                        layerFound = true;
                        break;
                    }
                }

                if (!layerFound)
                {
                    return false;
                }
            }
        }

        return true;
    }

    static VKAPI_ATTR VkBool32 VKAPI_CALL vulkanDebugCallback(VkDebugUtilsMessageSeverityFlagBitsEXT messageSeverity, VkDebugUtilsMessageTypeFlagsEXT messageType, const VkDebugUtilsMessengerCallbackDataEXT* pCallbackData, void* pUserData)
    {
        if ((pCallbackData != nullptr) && (pCallbackData->pMessage != nullptr))
        {
            if ((messageSeverity & VkDebugUtilsMessageSeverityFlagBitsEXT::VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) != 0u)
            {
                logError("Vulkan Validation Error: ", pCallbackData->pMessage);
            }
            else if ((messageSeverity & VkDebugUtilsMessageSeverityFlagBitsEXT::VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) != 0u)
            {
                logWarning("Vulkan Validation Warning: ", pCallbackData->pMessage);
            }
            else
            {
                logInfo("Vulkan Validation Info: ", pCallbackData->pMessage);
            }
        }

        return VK_FALSE;
    }

    [[nodiscard]] VkDebugUtilsMessengerCreateInfoEXT createDebugMessengerCreateInfo() noexcept
    {
        return VkDebugUtilsMessengerCreateInfoEXT{
            .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT,
            .pNext = nullptr,
            .flags = 0u,
            .messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT,
            .messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT,
            .pfnUserCallback = vulkanDebugCallback,
            .pUserData = nullptr
        };
    }

    /// <summary>
    /// Creates the messenger that forwards validation messages to the logger for the lifetime of the instance.
    /// Failure is not fatal: without a messenger, the validation layer prints to standard out.
    /// </summary>
    void createDebugMessenger([[maybe_unused]] RendererContext& context) noexcept
    {
        if constexpr (LITL_DEBUG)
        {
            if (vkCreateDebugUtilsMessengerEXT == nullptr)
            {
                logWarning("VK_EXT_debug_utils is not available. Vulkan validation messages will not be logged.");
                return;
            }

            const VkDebugUtilsMessengerCreateInfoEXT createInfo = createDebugMessengerCreateInfo();
            const VkResult result = vkCreateDebugUtilsMessengerEXT(context.device.vkInstance, &createInfo, nullptr, &context.device.vkDebugMessenger);

            if (result != VK_SUCCESS)
            {
                logWarning("Failed to create Vulkan debug messenger with result ", result, ". Vulkan validation messages will not be logged.");
                context.device.vkDebugMessenger = VK_NULL_HANDLE;
            }
        }
    }

    /// <summary>
    /// Creates the Vulkan instance that we will use.
    /// </summary>
    /// <returns></returns>
    bool createInstance(RendererContext& context) noexcept
    {
        // See: https://docs.vulkan.org/tutorial/latest/03_Drawing_a_triangle/00_Setup/01_Instance.html
        const VkApplicationInfo appInfo{
            .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
            .pApplicationName = "litl-engine",
            .pEngineName = "LITL",
            .apiVersion = LITL_VULKAN_VERSION,
        };

        uint32_t platformExtensionsCount = 0u;
        const char* const* platformExtensions = getRequiredPlatformExtensions(platformExtensionsCount);

        // The layer reads a 4-byte VkBool32 through the pointer, so it can not point to the (1-byte) bool of the configuration.
        const VkBool32 enableSyncValidation = context.config.enableSyncValidation ? VK_TRUE : VK_FALSE;

        const VkLayerSettingEXT layerSettingsExt[] = {
            // Enable synchronization validation to catch missing or wrong barriers, hazards, and memory access conflicts
            {
                .pLayerName = ValidationLayerKhronos,
                .pSettingName = "validate_sync", 
                .type = VK_LAYER_SETTING_TYPE_BOOL32_EXT, 
                .valueCount = 1, 
                .pValues = &enableSyncValidation 
            }
        };

        const VkLayerSettingsCreateInfoEXT layerExtSettings{
            .sType = VK_STRUCTURE_TYPE_LAYER_SETTINGS_CREATE_INFO_EXT,
            .pNext = nullptr,
            .settingCount = 1u,
            .pSettings = layerSettingsExt
        };

        // Chained into the instance, this only reports on vkCreateInstance and vkDestroyInstance. Everything in between is covered by createDebugMessenger.
        VkDebugUtilsMessengerCreateInfoEXT debugMessengerCreateInfo = createDebugMessengerCreateInfo();
        debugMessengerCreateInfo.pNext = &layerExtSettings;

        VkInstanceCreateInfo createInfo{
            .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
            .pNext = &debugMessengerCreateInfo,
            .pApplicationInfo = &appInfo,
            .enabledLayerCount = 0,
            .ppEnabledLayerNames = nullptr,
            .enabledExtensionCount = platformExtensionsCount,
            .ppEnabledExtensionNames = platformExtensions,
        };

        if constexpr (LITL_DEBUG)
        {
            // by default these just print to standard out. can use callbacks if needed. see: https://docs.vulkan.org/tutorial/latest/03_Drawing_a_triangle/00_Setup/02_Validation_layers.html#_message_callback
            createInfo.enabledLayerCount = static_cast<uint32_t>(RequiredValidationLayers.size());
            createInfo.ppEnabledLayerNames = RequiredValidationLayers.data();
        }

        VkResult result = vkCreateInstance(&createInfo, nullptr, &context.device.vkInstance);

        if (result != VK_SUCCESS)
        {
            logError("Failed to create Vulkan Instance with result ", result);
            return false;
        }

        // populate instance-level functions
        volkLoadInstance(context.device.vkInstance);

        createDebugMessenger(context);

        return true;
    }

    /// <summary>
    /// Creates the surface to which we will render.
    /// </summary>
    /// <returns></returns>
    bool createWindowSurface(RendererContext& context) noexcept
    {
        if (!createVkSurface(context))
        {
            logError("Failed to create Vulkan Window Surface");
            return false;
        }

        return true;
    }

    /// <summary>
    /// Checks the physical device for the first format in the provided candidates that supports the requested tiling + features.
    /// </summary>
    std::optional<VkFormat> findSupportedFormat(VkPhysicalDevice device, std::span<VkFormat const> candidateFormats, VkImageTiling tiling, VkFormatFeatureFlags features) noexcept
    {
        for (VkFormat vkFormat : candidateFormats)
        {
            VkFormatProperties formatProps;
            vkGetPhysicalDeviceFormatProperties(device, vkFormat, &formatProps);

            if (tiling == VK_IMAGE_TILING_LINEAR && (formatProps.linearTilingFeatures & features) == features)
            {
                return vkFormat;
            }
            else if (tiling == VK_IMAGE_TILING_OPTIMAL && (formatProps.optimalTilingFeatures & features) == features)
            {
                return vkFormat;
            }
        }

        return std::nullopt;
    }

    /// <summary>
    /// Checks the physical device for a support depth-stencil format.
    /// </summary>
    std::optional<VkFormat> findSupportedDepthStencilFormat(VkPhysicalDevice device) noexcept
    {
        // Our support depth formats that we want to check are supported by the physical device.
        // Note that order here matters are we select the first match. So save the non-stencil format(s) for last.
        const std::array<VkFormat, 3> candidateFormats{
            toVkFormat(DataFormat::D32_SFloat_S8_UInt),
            toVkFormat(DataFormat::D24_UNorm_S8_UInt),
            toVkFormat(DataFormat::D32_SFloat)
        };

        return findSupportedFormat(device, candidateFormats, VK_IMAGE_TILING_OPTIMAL, VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT);
    }

    /// <summary>
    /// Checks if the physical device has all of our required extensions.
    /// </summary>
    /// <param name="device"></param>
    /// <returns></returns>
    bool checkPhysicalDeviceExtensionSupport(VkPhysicalDevice device) noexcept
    {
        uint32_t extensionCount = 0;
        vkEnumerateDeviceExtensionProperties(device, nullptr, &extensionCount, nullptr);

        std::vector<VkExtensionProperties> availableExtensions(extensionCount);
        vkEnumerateDeviceExtensionProperties(device, nullptr, &extensionCount, availableExtensions.data());

        std::set<std::string> requiredExtensions(RequiredDeviceExtensions.begin(), RequiredDeviceExtensions.end());

        for (const auto& extension : availableExtensions)
        {
            requiredExtensions.erase(extension.extensionName);
        }

        if (!requiredExtensions.empty())
        {
            logWarning("One or more required Vulkan extensions are not available on the physical device:");

            for (const auto& extension : requiredExtensions)
            {
                logWarning("Missing required extensions: ", extension);
            }

            return false;
        }

        return true;
    }

    /// <summary>
    /// Checks the capabilities of the physical device to determine if it is suitable for our needs.
    /// </summary>
    /// <param name="device"></param>
    /// <returns></returns>
    [[nodiscard]] bool isPhysicalDeviceSuitable(VkPhysicalDevice device, VkPhysicalDeviceDescriptorIndexingProperties& vkIndexingProperties, float& maxAnisotropy) noexcept
    {
        // Don't need this for these demos, but in reality see: https://docs.vulkan.org/tutorial/latest/03_Drawing_a_triangle/00_Setup/03_Physical_devices_and_queue_families.html#_base_device_suitability_checks
        VkPhysicalDeviceProperties deviceProperties;

        vkGetPhysicalDeviceProperties(device, &deviceProperties);

        if ((deviceProperties.deviceType != VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) && (deviceProperties.deviceType != VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU))
        {
            logWarning("Candidate Vulkan Physical device has neither a discrete nor integrated GPU.");
            return false;
        }

        if (deviceProperties.limits.maxBoundDescriptorSets < static_cast<uint32_t>(DescriptorSetIndex::DescriptorSetMaxCount))
        {
            logWarning("Candidate Vulkan Physical device supports ", deviceProperties.limits.maxBoundDescriptorSets, " while we require ", static_cast<uint32_t>(DescriptorSetIndex::DescriptorSetMaxCount));
            return false;
        }

        if (!checkPhysicalDeviceExtensionSupport(device))
        {
            logWarning("Candidate Vulkan Physical device is missing extension support.");
            return false;
        }

        if (findSupportedDepthStencilFormat(device).has_value() == false)
        {
            logWarning("Candidate Vulkan Physical device does not provide a suitable depth-stencil format.");
            return false;
        }

        if (!doesPhysicalDeviceSupportRequiredFeatures(device))
        {
            logWarning("Candidate Vulkan Physical device does not support one or more required features.");
            return false;
        }

        maxAnisotropy = deviceProperties.limits.maxSamplerAnisotropy;

        vkIndexingProperties = VkPhysicalDeviceDescriptorIndexingProperties{
            .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_INDEXING_PROPERTIES,
            .pNext = nullptr
        };

        VkPhysicalDeviceProperties2 physicalProperties2{
            .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,
            .pNext = &vkIndexingProperties
        };

        vkGetPhysicalDeviceProperties2(device, &physicalProperties2);

        if ((vkIndexingProperties.maxDescriptorSetUpdateAfterBindSampledImages == 0u) ||
            (vkIndexingProperties.maxPerStageDescriptorUpdateAfterBindSampledImages == 0u))
        {
            return false;
        }

        return true;
    }

    /// <summary>
    /// Finds all relevant queue families present on the given physical device.
    /// </summary>
    /// <param name="device"></param>
    /// <param name="surface"></param>
    /// <returns></returns>
    QueueFamilyIndices findQueueFamilies(VkPhysicalDevice device, VkSurfaceKHR surface) noexcept
    {
        QueueFamilyIndices indices{};

        uint32_t queueFamilyCount = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(device, &queueFamilyCount, nullptr);

        if (queueFamilyCount == 0)
        {
            return indices;
        }

        std::vector<VkQueueFamilyProperties> queueFamilies(queueFamilyCount);
        vkGetPhysicalDeviceQueueFamilyProperties(device, &queueFamilyCount, queueFamilies.data());

        for (auto i = 0; i < queueFamilies.size(); ++i)
        {
            if (!indices.hasGraphicsIndex() && (queueFamilies[i].queueFlags & VK_QUEUE_GRAPHICS_BIT))
            {
                indices.setGraphicsIndex(i);
            }

            if (!indices.hasPresentIndex())
            {
                VkBool32 presentSupport = false;
                vkGetPhysicalDeviceSurfaceSupportKHR(device, i, surface, &presentSupport);

                if (presentSupport)
                {
                    indices.setPresentIndex(i);
                }
            }

            if (!indices.hasTransferIndex() && (queueFamilies[i].queueFlags & VK_QUEUE_TRANSFER_BIT))
            {
                indices.setTransferIndex(i);
            }

            if (indices.hasAll())
            {
                break;
            }
        }

        return indices;
    }

    /// <summary>
    /// Selects the best-fit physical device to integrate with.
    /// </summary>
    /// <returns></returns>
    bool selectPhysicalDevice(RendererContext& context) noexcept
    {
        uint32_t deviceCount = 0;
        vkEnumeratePhysicalDevices(context.device.vkInstance, &deviceCount, nullptr);

        if (deviceCount == 0)
        {
            return false;
        }

        std::vector<VkPhysicalDevice> availableDevices(deviceCount);
        vkEnumeratePhysicalDevices(context.device.vkInstance, &deviceCount, availableDevices.data());

        for (auto device : availableDevices)
        {
            auto queueFamilies = findQueueFamilies(device, context.device.vkSurface);

            if (isPhysicalDeviceSuitable(device, context.device.vkIndexingProperties, context.device.maxAnisotropy) && queueFamilies.hasAll())
            {
                auto swapChainSupport = SwapChainSupport::querySwapChainSupport(device, context.device.vkSurface);

                if (swapChainSupport.isSwapChainSufficient())
                {
                    context.device.vkPhysicalDevice = device;
                    break;
                }
            }
        }

        if (context.device.vkPhysicalDevice != VK_NULL_HANDLE)
        {
            logInfo("Selected Vulkan Physical Device");

            const auto uabMax = context.device.getUabRuntimeArrayCapacityFor(ShaderResourceType::SampledImage);
            
            context.device.vkDepthStencilFormat = findSupportedDepthStencilFormat(context.device.vkPhysicalDevice).value();     // confirmed present by isPhysicalDeviceSuitable
            context.device.texture2DTableCapacity = (litl::min)(context.config.globalTexture2DPoolCapacity, uabMax);
            context.device.texture2DArrayTableCapacity = (litl::min)(context.config.globalTexture2DArrayPoolCapacity, uabMax);
            context.device.texture2DCubeTableCapacity = (litl::min)(context.config.globalTexture2DCubePoolCapacity, uabMax);
            
            return true;
        }
        else
        {
            logError("Failed to find a suitable Vulkan Physical Device");
            return false;
        }
    }

    /// <summary>
    /// Creates the logical device and command queues.
    /// </summary>
    /// <returns></returns>
    bool createLogicalDevice(RendererContext& context) noexcept
    {
        auto queueFamilies = findQueueFamilies(context.device.vkPhysicalDevice, context.device.vkSurface);

        context.device.graphicsQueueIndex = queueFamilies.getGraphicsIndex();
        context.device.presentQueueIndex = queueFamilies.getPresentIndex();

        // Timestamp support: the tick length is per device, the number of meaningful bits is per queue family.
        {
            VkPhysicalDeviceProperties deviceProperties{};
            vkGetPhysicalDeviceProperties(context.device.vkPhysicalDevice, &deviceProperties);

            uint32_t queueFamilyCount = 0u;
            vkGetPhysicalDeviceQueueFamilyProperties(context.device.vkPhysicalDevice, &queueFamilyCount, nullptr);

            std::vector<VkQueueFamilyProperties> queueFamilyProperties(queueFamilyCount);
            vkGetPhysicalDeviceQueueFamilyProperties(context.device.vkPhysicalDevice, &queueFamilyCount, queueFamilyProperties.data());

            context.device.timestampPeriod = deviceProperties.limits.timestampPeriod;
            context.device.timestampValidBits = (context.device.graphicsQueueIndex < queueFamilyCount) ? queueFamilyProperties[context.device.graphicsQueueIndex].timestampValidBits : 0u;

            if (context.device.timestampValidBits == 0u)
            {
                logWarning("The graphics queue does not support timestamps. GPU timings will be unavailable.");
            }
        }

        std::vector<VkDeviceQueueCreateInfo> queueCreateInfos;
        std::set<uint32_t> uniqueQueueFamilies = { context.device.graphicsQueueIndex, context.device.presentQueueIndex };
        float queuePriorities[1] = { 1.0f };

        for (auto queueFamilyIndex : uniqueQueueFamilies)
        {
            queueCreateInfos.push_back(VkDeviceQueueCreateInfo{
                .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
                .queueFamilyIndex = queueFamilyIndex,
                .queueCount = 1,
                .pQueuePriorities = queuePriorities,
            });
        }

        const auto requiredFeaturesChain = createRequiredFeaturesChain();

        const VkDeviceCreateInfo deviceCreateInfo {
            .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
            .pNext = &requiredFeaturesChain.physicalDeviceFeatures,
            .queueCreateInfoCount = static_cast<uint32_t>(queueCreateInfos.size()),
            .pQueueCreateInfos = queueCreateInfos.data(),
            .enabledExtensionCount = static_cast<uint32_t>(RequiredDeviceExtensions.size()),
            .ppEnabledExtensionNames = RequiredDeviceExtensions.data()
        };

        const VkResult result = vkCreateDevice(context.device.vkPhysicalDevice, &deviceCreateInfo, nullptr, &context.device.vkDevice);

        if (result != VK_SUCCESS)
        {
            logError("Failed to create Vulkan Device with result ", result);
            return false;
        }

        // populate device-level functions
        volkLoadDevice(context.device.vkDevice);

        vkGetDeviceQueue(context.device.vkDevice, queueFamilies.getGraphicsIndex(), 0, &context.device.vkGraphicsQueue);
        vkGetDeviceQueue(context.device.vkDevice, queueFamilies.getPresentIndex(), 0, &context.device.vkPresentQueue);
        vkGetDeviceQueue(context.device.vkDevice, queueFamilies.getTransferIndex(), 0, &context.device.vkTransferQueue);

        if (context.device.vkGraphicsQueue == VK_NULL_HANDLE)
        {
            logError("Failed to retrieved Vulkan Graphics Queue");
            return false;
        }

        if (context.device.vkPresentQueue == VK_NULL_HANDLE)
        {
            logError("Failed to retrieve Vulkan Present Queue");
            return false;
        }

        return true;
    }

    bool createMemoryAllocator(RendererContext& context) noexcept
    {
        const VmaVulkanFunctions vulkanFunctions{
            .vkGetInstanceProcAddr = vkGetInstanceProcAddr,
            .vkGetDeviceProcAddr = vkGetDeviceProcAddr
        };

        const VmaAllocatorCreateInfo createVmaInfo{
            .flags = 
                VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT | 
                VMA_ALLOCATOR_CREATE_KHR_MAINTENANCE5_BIT,              // notify we are using VkBufferUsageFlags2
            .physicalDevice = context.device.vkPhysicalDevice,
            .device = context.device.vkDevice,
            .pVulkanFunctions = &vulkanFunctions,                       // wire together with Volk
            .instance = context.device.vkInstance,
            .vulkanApiVersion = LITL_VULKAN_VERSION
        };

        const VkResult result = vmaCreateAllocator(&createVmaInfo, &context.device.vmaAllocator);

        if (result != VK_SUCCESS)
        {
            logError("Failed to create Vulkan Memory Allocator with result ", result);
            return false;
        }

        return true;
    }

    bool createSwapChain(RendererContext& context, VkSwapchainKHR oldSwapchain) noexcept
    {
        context.window.wasResized = false;

        const auto frameBufferWidth = context.window.window->getFrameBufferWidth();
        const auto frameBufferHeight = context.window.window->getFrameBufferHeight();
        const auto swapChainSupport = SwapChainSupport::querySwapChainSupport(context.device.vkPhysicalDevice, context.device.vkSurface);
        const auto surfaceFormat = swapChainSupport.chooseSwapSurfaceFormat();
        const auto presentMode = swapChainSupport.chooseSwapPresentMode();
        const auto imageExtent = swapChainSupport.chooseSwapExtent(static_cast<int32_t>(frameBufferWidth), static_cast<int32_t>(frameBufferHeight));

        auto imageCount = swapChainSupport.capabilities.minImageCount + 1;

        if (swapChainSupport.capabilities.maxImageCount > 0)        // == 0 means no limit
        {
            imageCount = (min)(imageCount, swapChainSupport.capabilities.maxImageCount);
        }

        // Create the swapchain
        VkSwapchainCreateInfoKHR createSwapChainInfo{};
        createSwapChainInfo.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
        createSwapChainInfo.surface = context.device.vkSurface;
        createSwapChainInfo.minImageCount = imageCount;
        createSwapChainInfo.imageFormat = surfaceFormat.format;
        createSwapChainInfo.imageColorSpace = surfaceFormat.colorSpace;
        createSwapChainInfo.imageExtent = imageExtent;
        createSwapChainInfo.imageArrayLayers = 1;
        createSwapChainInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;    // for postprocessing see VK_IMAGE_USAGE_TRANSFER_DST_BIT (https://docs.vulkan.org/tutorial/latest/03_Drawing_a_triangle/01_Presentation/01_Swap_chain.html#_creating_the_swap_chain)
        createSwapChainInfo.preTransform = swapChainSupport.capabilities.currentTransform;
        createSwapChainInfo.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        createSwapChainInfo.presentMode = presentMode;
        createSwapChainInfo.clipped = VK_TRUE;
        createSwapChainInfo.oldSwapchain = oldSwapchain;

        auto queueIndices = findQueueFamilies(context.device.vkPhysicalDevice, context.device.vkSurface);
        uint32_t queueFamilyIndices[] = { queueIndices.getGraphicsIndex(), queueIndices.getPresentIndex() };

        if (queueIndices.getGraphicsIndex() != queueIndices.getPresentIndex())
        {
            createSwapChainInfo.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
            createSwapChainInfo.queueFamilyIndexCount = 2;
            createSwapChainInfo.pQueueFamilyIndices = queueFamilyIndices;
        }
        else
        {
            createSwapChainInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
            createSwapChainInfo.queueFamilyIndexCount = 0;
            createSwapChainInfo.pQueueFamilyIndices = nullptr;
        }

        VkResult result = vkCreateSwapchainKHR(context.device.vkDevice, &createSwapChainInfo, nullptr, &context.swapChain.vkSwapChain);

        if (result != VK_SUCCESS)
        {
            logError("Failed to create Vulkan Swap Chain with result ", result);
            return false;
        }

        // Retrieve the physical device swapchain images
        context.swapChain.vkSwapChainImageFormat = surfaceFormat.format;
        context.swapChain.vkSwapChainExtent = imageExtent;

        vkGetSwapchainImagesKHR(context.device.vkDevice, context.swapChain.vkSwapChain, &imageCount, nullptr);
        context.swapChain.vkSwapChainImages.resize(imageCount, VK_NULL_HANDLE);
        context.swapChain.vkSwapChainImageViews.resize(imageCount, VK_NULL_HANDLE);
        vkGetSwapchainImagesKHR(context.device.vkDevice, context.swapChain.vkSwapChain, &imageCount, context.swapChain.vkSwapChainImages.data());

        // Create color image views
        for (uint32_t i = 0u; i < imageCount; ++i)
        {
            const VkImageViewCreateInfo createImageViewInfo{
                .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
                .image = context.swapChain.vkSwapChainImages[i],
                .viewType = VK_IMAGE_VIEW_TYPE_2D,
                .format = context.swapChain.vkSwapChainImageFormat,
                .components = VkComponentMapping {
                    .r = VK_COMPONENT_SWIZZLE_IDENTITY,
                    .g = VK_COMPONENT_SWIZZLE_IDENTITY,
                    .b = VK_COMPONENT_SWIZZLE_IDENTITY,
                    .a = VK_COMPONENT_SWIZZLE_IDENTITY
                },
                .subresourceRange = VkImageSubresourceRange {
                    .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                    .baseMipLevel = 0,
                    .levelCount = 1,
                    .baseArrayLayer = 0,
                    .layerCount = 1
                }
            };

            result = vkCreateImageView(context.device.vkDevice, &createImageViewInfo, nullptr, &context.swapChain.vkSwapChainImageViews[i]);

            if (result != VK_SUCCESS)
            {
                logError("Failed to create Vulkan Swap Chain Image View with result ", result);
                return false;
            }
        }

        return true;
    }

    bool createCommandPool(RendererContext& context) noexcept
    {
        // https://docs.vulkan.org/tutorial/latest/03_Drawing_a_triangle/03_Drawing/01_Command_buffers.html

        const VkCommandPoolCreateInfo standardCommandPoolInfo{
            .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
            .flags = VkCommandPoolCreateFlagBits::VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,       // Allow command buffers to be rerecorded individually, without this flag they all have to be reset together
            .queueFamilyIndex = context.device.graphicsQueueIndex
        };

        VkResult result = vkCreateCommandPool(context.device.vkDevice, &standardCommandPoolInfo, nullptr, &context.device.vkCommandPool);

        if (result != VK_SUCCESS)
        {
            logError("Failed to create Vulkan Command Buffer Pool with result ", result);
            return false;
        }

        const VkCommandPoolCreateInfo transientCommandPoolInfo{
            .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
            .flags = VkCommandPoolCreateFlagBits::VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT | VkCommandPoolCreateFlagBits::VK_COMMAND_POOL_CREATE_TRANSIENT_BIT,
            .queueFamilyIndex = context.device.graphicsQueueIndex
        };

        result = vkCreateCommandPool(context.device.vkDevice, &transientCommandPoolInfo, nullptr, &context.device.vkCommandPoolTransient);

        if (result != VK_SUCCESS)
        {
            logError("Failed to create transient Vulkan Command Buffer Pool with result ", result);
            return false;
        }

        return true;
    }

    bool createFrameSyncObjects(RendererContext& context) noexcept
    {
        const VkSemaphoreCreateInfo presentSemaphoreInfo{
            .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO
        };

        const VkFenceCreateInfo renderFenceInfo{
            .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,
            .flags = VK_FENCE_CREATE_SIGNALED_BIT
        };

        // Note that frameSync count is tied to FRAMES_IN_FLIGHT (which is currently 2)
        context.renderInfo.frameSyncInfo.resize(context.renderInfo.frame.framesInFlight);

        for (size_t i = 0; i < context.renderInfo.frame.framesInFlight; ++i)
        {
            auto& frameSyncInfo = context.renderInfo.frameSyncInfo[i];

            // Command Buffer
            frameSyncInfo.commandBuffer = context.resources.createCommandBuffer({});

            // Present Semaphore
            const auto presentCompleteSemaphoreResult = vkCreateSemaphore(context.device.vkDevice, &presentSemaphoreInfo, nullptr, &frameSyncInfo.presentCompleteSemaphore);

            if (presentCompleteSemaphoreResult != VK_SUCCESS)
            {
                logError("Failed to create Vulkan Present Complete Semaphore with result ", presentCompleteSemaphoreResult);
                return false;
            }

            // Render Fence
            const auto renderFenceResult = vkCreateFence(context.device.vkDevice, &renderFenceInfo, nullptr, &frameSyncInfo.renderFence);

            if (renderFenceResult != VK_SUCCESS)
            {
                logError("Failed to create Vulkan Render Fence with result ", renderFenceResult);
                return false;
            }

            // Destruction Queue
            frameSyncInfo.destructionQueue = std::make_unique<DestructionQueue>();
            frameSyncInfo.destructionQueue->build(context);

            // Per-Frame Staging Arenas
            frameSyncInfo.stagingBufferArena = std::make_unique<StagingBuffer>();
            frameSyncInfo.stagingBufferArena->build(context);

            frameSyncInfo.stagingTextureArena = std::make_unique<StagingTexture>();
            frameSyncInfo.stagingTextureArena->build(context);

            // Per-Frame Descriptor Pools
            const VkDescriptorPoolSize sizes[]{
                VkDescriptorPoolSize {
                    .type = VkDescriptorType::VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                    .descriptorCount = context.config.descriptorSet.uboCount
                },
                VkDescriptorPoolSize {
                    .type = VkDescriptorType::VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                    .descriptorCount = context.config.descriptorSet.ssboCount
                },
                VkDescriptorPoolSize {
                    .type = VkDescriptorType::VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
                    .descriptorCount = context.config.descriptorSet.textureCount
                },
                VkDescriptorPoolSize {
                    .type = VkDescriptorType::VK_DESCRIPTOR_TYPE_SAMPLER,
                    .descriptorCount = context.config.descriptorSet.samplerCount
                },
            };

            frameSyncInfo.descriptorSetAllocator = std::make_unique<DescriptorSetAllocator>();
            frameSyncInfo.descriptorSetAllocator->build(context, context.config.descriptorSet.setsPerPool, sizes);

            // Per-Frame GPU Timestamps
            frameSyncInfo.timestampQueries = std::make_unique<TimestampQueryPool>();

            if (!frameSyncInfo.timestampQueries->build(context, context.config.maxGpuTimestampScopes))
            {
                return false;
            }
        }

        return true;
    }

    bool createFrameDepthTextures(RendererContext& context, uint32_t count) noexcept
    {
        TextureResourceDescriptor depthDescriptor{
            .dimensions = TextureDimensions::Texture2D,
            .width = context.swapChain.vkSwapChainExtent.width,
            .height = context.swapChain.vkSwapChainExtent.height,
            .depth = 1u,
            .format = fromVkFormat(context.device.vkDepthStencilFormat),
            .usage = TextureUsageFlagBits::DepthStencilAttachment | TextureUsageFlagBits::Sampled,
            .memory = BufferMemoryType::Auto,
            .memoryUsage = BufferMemoryUsage::GpuOnly,
            .sharing = SharingMode::Exclusive,
            .mipLevels = 1u,
            .arrayLayers = 1u,
            .sampleCount = MultisampleCount::Count1,
            .isCubeMap = false,
            .residesInTextureTable = false
        };

        for (uint32_t i = 0u; i < context.renderInfo.frame.framesInFlight; ++i)
        {
            depthDescriptor.name = std::format("Internal_DepthTexture_{}_{}", i, count);        // Increment the name on swapchain recreation
            context.renderInfo.frameSyncInfo[i].depthTexture = context.resources.createTexture(depthDescriptor);
            auto* depthTexture = context.resources.getTexture(context.renderInfo.frameSyncInfo[i].depthTexture);

            if (depthTexture == nullptr)
            {
                logError("Failed to create Vulkan Swap Chain Depth Texture");
                return false;
            }
        }

        return true;
    }

    bool createImageSyncObjects(RendererContext& context) noexcept
    {
        const VkSemaphoreCreateInfo renderSemaphoreInfo{
            .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO
        };

        // Note that imageSync count is tied to swapchain image count (which is the device minimum + 1 (so 3 on this machine))
        context.renderInfo.imageSyncInfo.clear();
        context.renderInfo.imageSyncInfo.resize(context.swapChain.vkSwapChainImages.size());

        for (size_t i = 0; i < context.swapChain.vkSwapChainImages.size(); ++i)
        {
            const auto renderCompleteSemaphoreResult = vkCreateSemaphore(context.device.vkDevice, &renderSemaphoreInfo, nullptr, &context.renderInfo.imageSyncInfo[i].renderCompleteSemaphore);

            if (renderCompleteSemaphoreResult != VK_SUCCESS)
            {
                logError("Failed to create Vulkan Render Complete Semaphore with result ", renderCompleteSemaphoreResult);
                return false;
            }
        }

        return true;
    }

    bool createPipelineCache(RendererContext& context) noexcept
    {
        // TODO save/load cache to disk mechanism
        const VkPipelineCacheCreateInfo cacheInfo{
            .sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .initialDataSize = 0,
            .pInitialData = nullptr
        };

        const VkResult result = vkCreatePipelineCache(context.device.vkDevice, &cacheInfo, nullptr, &context.device.vkPipelineCache);

        if (result != VK_SUCCESS)
        {
            logError("Failed to create Vulkan Pipeline Cache with result ", result);
            return false;
        }

        return true;
    }

    bool createGlobalResources(RendererContext& context) noexcept
    {
        // The ordering below is paramount and can not change.
        // PipelineLayoutCache (buildLate) depends on TextureTable, TextureTable depends on SamplerArray, SamplerArray depends on SamplerCache (buildEarly).

        context.resources.buildEarly(context);

        if (!context.samplerArray.build(context))
        {
            logError("Failed to create Vulkan global sampler array.");
            return false;
        }

        if (!context.textureTable.build(context))
        {
            logError("Failed to create Vulkan global texture table.");
            return false;
        }

        context.resources.buildLate();

        return true;
    }

    // -------------------------------------------------------------------------------------
    // Destruction
    // -------------------------------------------------------------------------------------

    void cleanupResources(RendererContext& context) noexcept;
    void cleanupPipelineCache(RendererContext& context) noexcept;
    void cleanupFrameDepthTextures(RendererContext& context) noexcept;
    void cleanupFrameSync(RendererContext& context) noexcept;
    void cleanupImageSync(RendererContext& context) noexcept;
    void cleanupSwapChainImages(RendererContext& context) noexcept;
    void cleanupSwapChain(RendererContext& context, VkSwapchainKHR swapchain) noexcept;
    void cleanupDevice(RendererContext& context) noexcept;
    void recreateSwapchain(RendererContext& context) noexcept;
    void cleanupTextureTable(RendererContext& context) noexcept;
    void cleanupSamplerArray(RendererContext& context) noexcept;

    void destroy(litl::RendererContext* context) noexcept
    {
        auto* vulkanContext = unwrap(context);

        vkDeviceWaitIdle(vulkanContext->device.vkDevice);

        cleanupPipelineCache(*vulkanContext);
        cleanupFrameDepthTextures(*vulkanContext);
        cleanupFrameSync(*vulkanContext);
        cleanupImageSync(*vulkanContext);
        cleanupSwapChainImages(*vulkanContext);
        cleanupSwapChain(*vulkanContext, vulkanContext->swapChain.vkSwapChain);
        cleanupTextureTable(*vulkanContext);
        cleanupSamplerArray(*vulkanContext);                    // Must occur before the resource manager is destroyed
        cleanupResources(*vulkanContext);
        cleanupDevice(*vulkanContext);

        delete vulkanContext;
    }

    void cleanupResources(RendererContext& context) noexcept
    {
        context.resources.destroy();
    }

    void cleanupPipelineCache(RendererContext& context) noexcept
    {
        if (context.device.vkPipelineCache != VK_NULL_HANDLE)
        {
            vkDestroyPipelineCache(context.device.vkDevice, context.device.vkPipelineCache, nullptr);
            context.device.vkPipelineCache = VK_NULL_HANDLE;
        }
    }

    void cleanupFrameDepthTextures(RendererContext& context) noexcept
    {
        for (auto& frameInfo : context.renderInfo.frameSyncInfo)
        {
            // Note we destroy immediately. At this point the renderer has already vkDeviceWaitIdle so there is nothing using the texture.
            context.resources.destroyTexture(frameInfo.depthTexture);
            frameInfo.depthTexture = {};
        }
    }

    void cleanupFrameSync(RendererContext& context) noexcept
    {
        for (auto& frameInfo : context.renderInfo.frameSyncInfo)
        {
            if (frameInfo.destructionQueue != nullptr)
            {
                frameInfo.destructionQueue->process();
            }

            context.resources.destroyCommandBuffer(frameInfo.commandBuffer);
            frameInfo.commandBuffer = {};

            if (frameInfo.presentCompleteSemaphore != VK_NULL_HANDLE)
            {
                vkDestroySemaphore(context.device.vkDevice, frameInfo.presentCompleteSemaphore, nullptr);
            }

            if (frameInfo.renderFence != VK_NULL_HANDLE)
            {
                vkDestroyFence(context.device.vkDevice, frameInfo.renderFence, nullptr);
            }

            frameInfo.stagingBufferArena->destroy();
            frameInfo.stagingTextureArena->destroy();
            frameInfo.descriptorSetAllocator->destroy();

            if (frameInfo.timestampQueries != nullptr)
            {
                frameInfo.timestampQueries->destroy();
            }
        }

        context.renderInfo.frameSyncInfo.clear();
    }

    void cleanupImageSync(RendererContext& context) noexcept
    {
        for (auto& imageInfo : context.renderInfo.imageSyncInfo)
        {
            if (imageInfo.renderCompleteSemaphore != VK_NULL_HANDLE)
            {
                vkDestroySemaphore(context.device.vkDevice, imageInfo.renderCompleteSemaphore, nullptr);
            }
        }

        context.renderInfo.imageSyncInfo.clear();
    }

    void cleanupSwapChainImages(RendererContext& context) noexcept
    {
        if (!context.swapChain.vkSwapChainImageViews.empty())
        {
            // Note: only have to destroy the views since we explicitly made them, and not the underlying images.
            // Those will be destroyed alongside the swap chain itself since it made them.
            for (auto imageView : context.swapChain.vkSwapChainImageViews)
            {
                vkDestroyImageView(context.device.vkDevice, imageView, nullptr);
            }

            context.swapChain.vkSwapChainImageViews.clear();
        }
    }

    void cleanupSwapChain(RendererContext& context, VkSwapchainKHR swapchain) noexcept
    {
        if (swapchain != VK_NULL_HANDLE)
        {
            vkDestroySwapchainKHR(context.device.vkDevice, swapchain, nullptr);
        }
    }

    void cleanupDevice(RendererContext& context) noexcept
    {
        if (context.device.vkCommandPoolTransient != VK_NULL_HANDLE)
        {
            vkDestroyCommandPool(context.device.vkDevice, context.device.vkCommandPoolTransient, nullptr);
            context.device.vkCommandPoolTransient = VK_NULL_HANDLE;
        }

        if (context.device.vkCommandPool != VK_NULL_HANDLE)
        {
            vkDestroyCommandPool(context.device.vkDevice, context.device.vkCommandPool, nullptr);
            context.device.vkCommandPool = VK_NULL_HANDLE;
        }

        if (context.device.vkSurface != VK_NULL_HANDLE)
        {
            vkDestroySurfaceKHR(context.device.vkInstance, context.device.vkSurface, nullptr);
            context.device.vkSurface = VK_NULL_HANDLE;
        }

        if (context.device.vmaAllocator != VK_NULL_HANDLE)
        {
            vmaDestroyAllocator(context.device.vmaAllocator);
            context.device.vmaAllocator = VK_NULL_HANDLE;
        }

        if (context.device.vkDevice != VK_NULL_HANDLE)
        {
            vkDestroyDevice(context.device.vkDevice, nullptr);
            context.device.vkDevice = VK_NULL_HANDLE;
        }

        // Destroyed as late as possible, so that errors from the rest of the teardown are still logged.
        if (context.device.vkDebugMessenger != VK_NULL_HANDLE)
        {
            vkDestroyDebugUtilsMessengerEXT(context.device.vkInstance, context.device.vkDebugMessenger, nullptr);
            context.device.vkDebugMessenger = VK_NULL_HANDLE;
        }

        if (context.device.vkInstance != VK_NULL_HANDLE)
        {
            vkDestroyInstance(context.device.vkInstance, nullptr);
            context.device.vkInstance = VK_NULL_HANDLE;
        }
    }

    void waitForValidFramebufferSize(RendererContext& context) noexcept
    {
        while (context.window.window->getFrameBufferWidth() == 0u || context.window.window->getFrameBufferHeight() == 0u)
        {
            context.window.window->blockForEvents();
        }
    }

    namespace
    {
        static uint32_t s_swapchainRecreateCount = 0u;
    }

    void recreateSwapchain(RendererContext& context) noexcept
    {
        s_swapchainRecreateCount++;

        // Wait for a valid recreation state
        waitForValidFramebufferSize(context);           // wait for frame buffer to have non-zero dimensions (minimized, etc.)
        vkDeviceWaitIdle(context.device.vkDevice);      // wait for all resources to be free

        VkSwapchainKHR oldSwapchain = context.swapChain.vkSwapChain;

        cleanupSwapChainImages(context);
        createSwapChain(context, oldSwapchain);         // pass in the old swapchain to make creating the new one
        cleanupSwapChain(context, oldSwapchain);        // destroy the old one

        cleanupFrameDepthTextures(context);
        createFrameDepthTextures(context, s_swapchainRecreateCount);

        // Swapchain image count _can_ change. So must recreate the image sync objects.
        cleanupImageSync(context);
        createImageSyncObjects(context);
    }

    void cleanupTextureTable(RendererContext& context) noexcept
    {
        context.textureTable.destroy();
    }

    void cleanupSamplerArray(RendererContext& context) noexcept
    {
        context.samplerArray.destroy();
    }
}