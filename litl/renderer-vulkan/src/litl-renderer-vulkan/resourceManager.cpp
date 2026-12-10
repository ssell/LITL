#include <array>
#include <cstring>
#include <format>

#include "litl-core/hash.hpp"
#include "litl-core/id.hpp"
#include "litl-core/logging/logging.hpp"
#include "litl-renderer-vulkan/renderer.hpp"
#include "litl-renderer-vulkan/conversions.hpp"
#include "litl-renderer/reflection.hpp"

namespace litl::vulkan
{
    namespace
    {
        /// <summary>
        /// Generates an unique name/id for the resource if one was not provided by the user.
        /// </summary>
        template<typename T>
        std::string generateResourceId(std::string const& userProvidedName, std::string_view prefix)
        {
            if (!userProvidedName.empty())
            {
                return userProvidedName;
            }
            else
            {
                return generateId<T>(prefix);
            }
        }
    }
    void ResourceManager::buildEarly(RendererContext& context) noexcept
    {
        m_pContext = &context;
        m_samplerCache.build(context.device.vkDevice);
    }

    void ResourceManager::buildLate() noexcept
    {
        m_pipelineLayoutCache.build(m_pContext->device.vkDevice, DescriptorSetRuntimeArrayCapacities{
            .accelerationStructure = m_pContext->device.getUabRuntimeArrayCapacityFor(ShaderResourceType::AccelerationStructure),
            .imageBuffer = m_pContext->device.getUabRuntimeArrayCapacityFor(ShaderResourceType::ImageBuffer),
            .inputAttachment = m_pContext->device.getUabRuntimeArrayCapacityFor(ShaderResourceType::InputAttachment),
            .sampledImage = m_pContext->device.texture2DTableCapacity + m_pContext->device.texture2DArrayTableCapacity + m_pContext->device.texture2DCubeTableCapacity,
            .sampler = m_pContext->device.getUabRuntimeArrayCapacityFor(ShaderResourceType::Sampler),
            .storageBuffer = m_pContext->device.getUabRuntimeArrayCapacityFor(ShaderResourceType::StorageBuffer),
            .storageImage = m_pContext->device.getUabRuntimeArrayCapacityFor(ShaderResourceType::StorageImage),
            .uniformBuffer = m_pContext->device.getUabRuntimeArrayCapacityFor(ShaderResourceType::UniformBuffer)
        }, m_pContext->textureTable.getDescriptorSetLayout());
    }

    void ResourceManager::destroy() noexcept
    {
        logInfo("Destroying Vulkan Resource Manager ...");

        vkDeviceWaitIdle(m_pContext->device.vkDevice);

        // ---- Command Buffers

        std::vector<CommandBufferHandle> commandBufferHandles;
        m_commandBufferPool.getAllHandles(commandBufferHandles);

        logTrace("... destroying ", commandBufferHandles.size(), " Command Buffer handles.");

        for (auto commandBufferHandle : commandBufferHandles)
        {
            destroyCommandBuffer(commandBufferHandle);
        }

        // ---- Graphics Pipelines

        std::vector<GraphicsPipelineHandle> graphicsPipelineHandles;
        m_graphicsPipelinePool.getAllHandles(graphicsPipelineHandles);

        logTrace("... destroying ", graphicsPipelineHandles.size(), " Graphic Pipeline handles.");

        for (auto graphicsPipelineHandle : graphicsPipelineHandles)
        {
            destroyGraphicsPipeline(graphicsPipelineHandle);
        }

        // ---- Pipeline Layouts

        logTrace("... destroying Pipeline Layout Cache.");
        m_pipelineLayoutCache.destroy();

        // ---- Buffers

        std::vector<BufferHandle> bufferHandles;
        m_bufferPool.getAllHandles(bufferHandles);

        logTrace("... destroying ", bufferHandles.size(), " Buffer handles.");

        for (auto bufferHandle : bufferHandles)
        {
            destroyBuffer(bufferHandle);
        }

        // ---- Samplers

        std::vector<SamplerHandle> samplerHandles;
        m_samplerPool.getAllHandles(samplerHandles);

        logTrace("... destroying ", samplerHandles.size(), " Sampler handles.");

        for (auto samplerHandle : samplerHandles)
        {
            destroySampler(samplerHandle);
        }

        // ---- Textures

        std::vector<TextureResourceHandle> textureHandles;
        m_texturePool.getAllHandles(textureHandles);

        logTrace("... destroying ", textureHandles.size(), " Texture handles.");

        for (auto textureHandle : textureHandles)
        {
            destroyTexture(textureHandle);
        }

        // ---- Shader Modules

        std::vector<ShaderModuleHandle> shaderModuleHandles;
        shaderModuleHandles.reserve(m_shaderModuleMap.size());

        for (auto const& [_, handle] : m_shaderModuleMap)
        {
            shaderModuleHandles.push_back(handle);
        }

        logTrace("... destroying ", shaderModuleHandles.size(), " ShaderModule handles.");

        for (auto shaderModuleHandle : shaderModuleHandles)
        {
            destroyShaderModule(shaderModuleHandle);
        }

    }

    //--------------------------------------------------------------------------------------
    // Buffer
    //--------------------------------------------------------------------------------------

    BufferHandle ResourceManager::createBuffer(BufferDescriptor const& descriptor) noexcept
    {
        BufferResource resource{ .descriptor = descriptor };

        const VkBufferUsageFlags2CreateInfo bufferCreate2Info{
            .sType = VK_STRUCTURE_TYPE_BUFFER_USAGE_FLAGS_2_CREATE_INFO,
            .pNext = nullptr,
            .usage = toVkBufferUsageFlag(descriptor.type)
        };

        const VkBufferCreateInfo bufferInfo{
            .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
            .pNext = &bufferCreate2Info,
            .flags = 0,
            .size = descriptor.bytes,
            .usage = 0,         // usage routed through .pNext
            .sharingMode = toVkSharingMode(descriptor.sharing),
            .queueFamilyIndexCount = 0,
            .pQueueFamilyIndices = nullptr
        };

        // ^ todo concurrent sharing mode

        const VmaAllocationCreateInfo allocationInfo{
            .flags = toVmaAllocationCreateFlag(descriptor.memoryUsage),
            .usage = toVmaMemoryUsage(descriptor.memory)
        };

        const VkResult createResult = vmaCreateBuffer(m_pContext->device.vmaAllocator, &bufferInfo, &allocationInfo, &resource.vkBuffer, &resource.allocation, &resource.allocationInfo);
        
        if (createResult != VK_SUCCESS)
        {
            logError("Failed to create Vulkan Buffer with result ", createResult);
            return {};
        }

        resource.memoryMap.persistent = resource.allocationInfo.pMappedData;

        if (has_any(descriptor.type, BufferTypeFlagBits::BufferDeviceAddress))
        {
            VkBufferDeviceAddressInfo bdaInfo{
                .sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO,
                .buffer = resource.vkBuffer
            };

            resource.memoryMap.bdaAddress = vkGetBufferDeviceAddress(m_pContext->device.vkDevice, &bdaInfo);
        }

        const BufferHandle handle = m_bufferPool.create(resource);

        if (descriptor.memoryUsage == BufferMemoryUsage::PersistentMap)
        {
            // As per https://gpuopen-librariesandsdks.github.io/VulkanMemoryAllocator/html/usage_patterns.html, need to check where the allocation ended up.
            VkMemoryPropertyFlags memoryPropertyFlags;
            vmaGetAllocationMemoryProperties(m_pContext->device.vmaAllocator, resource.allocation, &memoryPropertyFlags);

            if (!(memoryPropertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT))
            {
                // The allocation ended up in non-mappable memory. Requires a dedicated staging buffer.
                BufferResource stagingBufferResource{};

                const VkBufferCreateInfo stagingBufferInfo{
                    .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
                    .size = descriptor.bytes,
                    .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT
                };

                const VmaAllocationCreateInfo stagingBufferAllocationInfo{
                    .flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT,
                    .usage = VMA_MEMORY_USAGE_AUTO
                };

                const VkResult createStagingResult = vmaCreateBuffer(m_pContext->device.vmaAllocator, &stagingBufferInfo, &stagingBufferAllocationInfo, &stagingBufferResource.vkBuffer, &stagingBufferResource.allocation, &stagingBufferResource.allocationInfo);

                if (createStagingResult != VK_SUCCESS)
                {
                    logError("Failed to create staging buffer for persistently-mapped Vulkan Buffer with result ", createStagingResult);
                    destroyBuffer(handle);
                    return {};
                }

                const BufferHandle stagingBufferHandle = m_bufferPool.create(stagingBufferResource);
                m_bufferPool.get(handle)->stagingBuffer = stagingBufferHandle;
            }
        }
        
        return handle;
    }

    BufferResource* ResourceManager::getBuffer(BufferHandle handle) noexcept
    {
        return m_bufferPool.get(handle);
    }

    void ResourceManager::destroyBuffer(BufferHandle handle) noexcept
    {
        BufferResource* resource = m_bufferPool.get(handle);

        if (resource != nullptr)
        {
            if (resource->stagingBuffer.isValid())
            {
                destroyBuffer(resource->stagingBuffer);
            }

            if (resource->vkBuffer != VK_NULL_HANDLE)
            {
                vmaDestroyBuffer(m_pContext->device.vmaAllocator, resource->vkBuffer, resource->allocation);
            }

            m_bufferPool.destroy(handle);
        }
    }

    void ResourceManager::deferDestroyBuffer(BufferHandle handle) noexcept
    {
        BufferResource* resource = m_bufferPool.get(handle);

        if (resource != nullptr)
        {
            if (resource->stagingBuffer.isValid())
            {
                deferDestroyBuffer(resource->stagingBuffer);
            }

            if (resource->vkBuffer != VK_NULL_HANDLE)
            {
                m_pContext->getCurrFrameSyncInfo().destructionQueue->enqueue(handle);
            }
        }
    }

    //--------------------------------------------------------------------------------------
    // CommandBuffer
    //--------------------------------------------------------------------------------------

    CommandBufferHandle ResourceManager::createCommandBuffer(CommandBufferDescriptor const& descriptor) noexcept
    {
        CommandBufferResource resource{
            .vkCommandPool = (descriptor.isTransient ? m_pContext->device.vkCommandPoolTransient : m_pContext->device.vkCommandPool),
            .isTransient = descriptor.isTransient
        };

        const VkCommandBufferAllocateInfo allocateInfo{
            .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
            .commandPool = resource.vkCommandPool,
            .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
            .commandBufferCount = 1u
        };

        const VkResult result = vkAllocateCommandBuffers(m_pContext->device.vkDevice, &allocateInfo, &resource.vkCommandBuffer);

        if (result != VK_SUCCESS)
        {
            logError("Failed to create Vulkan CommandBuffer with result ", result);
            return {};
        }

        return m_commandBufferPool.create(resource);
    }

    CommandBufferResource* ResourceManager::getCommandBuffer(CommandBufferHandle handle) noexcept
    {
        return m_commandBufferPool.get(handle);
    }

    void ResourceManager::destroyCommandBuffer(CommandBufferHandle handle) noexcept
    {
        CommandBufferResource* resource = m_commandBufferPool.get(handle);

        if (resource != nullptr)
        {
            if (resource->vkCommandBuffer != VK_NULL_HANDLE)
            {
                vkFreeCommandBuffers(m_pContext->device.vkDevice, resource->vkCommandPool, 1, &resource->vkCommandBuffer);
            }

            m_commandBufferPool.destroy(handle);
        }
    }

    //--------------------------------------------------------------------------------------
    // Shared Compute and Graphics
    //--------------------------------------------------------------------------------------

    namespace
    {
        /// <summary>
        /// Specialization constant data that needs to persist until the pipelines are created.
        /// </summary>
        struct SpecConstantData
        {
            VkSpecializationInfo vkSpecConstants;
            std::vector<VkSpecializationMapEntry> vkSpecEntries;
            std::vector<std::byte> data;
        };

        void createVkSpecializationInfo(SpecializationConstants const& specConstants, SpecConstantData& specConstantData) noexcept
        {
            if (specConstants.entries.empty())
            {
                return;
            }

            specConstantData.vkSpecEntries.reserve(specConstants.entries.size());

            uint64_t totalByteSize = 0ull;

            for (const auto& entry : specConstants.entries)
            {
                totalByteSize += entry.size;
            }

            specConstantData.data.resize(totalByteSize, std::byte(0));
            uint64_t offset = 0ull;

            for (const auto& entry : specConstants.entries)
            {
                specConstantData.vkSpecEntries.push_back(VkSpecializationMapEntry{
                    .constantID = entry.id,
                    .offset = static_cast<uint32_t>(totalByteSize),
                    .size = entry.size
                    });

                std::memcpy(specConstantData.data.data() + offset, entry.data.data(), entry.size);
                offset += entry.size;
            }

            specConstantData.vkSpecConstants.mapEntryCount = static_cast<uint32_t>(specConstantData.vkSpecEntries.size());
            specConstantData.vkSpecConstants.pMapEntries = specConstantData.vkSpecEntries.data();
            specConstantData.vkSpecConstants.dataSize = specConstantData.data.size();
            specConstantData.vkSpecConstants.pData = specConstantData.data.data();
        }

        void createPipelineShaderStageCreateInfo(ShaderModuleResource* resource, PipelineShaderDescriptor const& shaderDescriptor, std::array<VkPipelineShaderStageCreateInfo, 7>& stages, uint32_t& count, PipelineLayoutDescriptorCreateInfo& pipelineLayoutDescriptorCreateInfo, VkSpecializationInfo const& vkSpecConstants) noexcept
        {
            if (resource == nullptr)
            {
                return;
            }

            auto entryPoint = resource->reflection.getEntryPoint(shaderDescriptor.entryPoint);

            if (!entryPoint.has_value() || (*entryPoint) == nullptr)
            {
                logWarning("Vulkan Graphics Pipeline creation requested invalid shader with entry point of '", shaderDescriptor.entryPoint, "'");
                return;
            }

            stages[count++] = VkPipelineShaderStageCreateInfo{
                    .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                    .pNext = nullptr,
                    .flags = 0,
                    .stage = static_cast<VkShaderStageFlagBits>(toVkShaderStageFlags(shaderDescriptor.stage)),
                    .module = resource->vkShaderModule,
                    .pName = shaderDescriptor.entryPoint.c_str(),
                    .pSpecializationInfo = &vkSpecConstants
            };

            pipelineLayoutDescriptorCreateInfo.stages.push_back(PipelineLayoutDescriptorShaderModuleInfo{
                .resource = resource,
                .stage = shaderDescriptor.stage,
                .entryPoint = shaderDescriptor.entryPoint
                });
        }

        /// <summary>
        /// From the merge pipeline layout descriptors, populates the PipelineResourceMap which is used during buffer/resource binding
        /// to map a resource name (in the form of a StringId) to the bound resource set, binding, and type.
        /// </summary>
        void populatePipelineResourceMap(std::vector<PipelineResourceBinding>& resourceMapBindings, PipelineLayoutDescriptor const& pipelineLayout) noexcept
        {
            for (uint32_t set = 0u; set < static_cast<uint32_t>(pipelineLayout.setLayouts.size()); ++set)
            {
                for (uint32_t binding = 0u; binding < static_cast<uint32_t>(pipelineLayout.setLayouts[set].bindings.size()); ++binding)
                {
                    auto& boundResource = pipelineLayout.setLayouts[set].bindings[binding];

                    resourceMapBindings.push_back(PipelineResourceBinding{
                        .id = boundResource.id,
                        .type = boundResource.type,
                        .set = set,
                        .binding = boundResource.binding
                        });
                }
            }
        }

        [[nodiscard]] VkPipelineLayout createVkPipelineLayout(ResourceManager& resources, PipelineLayoutDescriptorCreateInfo& pipelineLayoutDescriptorCreateInfo, PipelineResource& pipelineResource) noexcept
        {
            PipelineLayoutDescriptor pipelineLayoutDescriptor{};
            const MergeShaderReflectionResult mergeResult = createPipelineLayoutDescriptor(pipelineLayoutDescriptorCreateInfo, pipelineLayoutDescriptor);

            if (mergeResult != MergeShaderReflectionResult::Success)
            {
                logError("Failed to create Vulkan Compute Pipeline due to failed pipeline layout merger with result '", MergeShaderReflectionResultStrings[static_cast<uint32_t>(mergeResult)], "'");
                return VK_NULL_HANDLE;
            }

            const VkPipelineLayout vkPipelineLayout = resources.getOrCreatePipelineLayout(pipelineLayoutDescriptor);

            if (vkPipelineLayout == VK_NULL_HANDLE)
            {
                logError("Failed to create Vulkan Compute Pipeline due to failure to get or create Pipeline Layout");
                return VK_NULL_HANDLE;
            }

            populatePipelineResourceMap(pipelineResource.resourceMap.resources, pipelineLayoutDescriptor);

            pipelineResource.setLayouts.reserve(pipelineLayoutDescriptor.setLayouts.size());

            for (auto i = 0u; i < static_cast<uint32_t>(pipelineLayoutDescriptor.setLayouts.size()); ++i)
            {
                pipelineResource.setLayouts.push_back(resources.getOrCreateSetLayout(pipelineLayoutDescriptor.setLayouts[i], i));
            }

            for (auto const& pushConstant : pipelineLayoutDescriptor.pushConstants)
            {
                pipelineResource.pushConstantStages |= pushConstant.stages;
            }

            return vkPipelineLayout;
        }
    }

    //--------------------------------------------------------------------------------------
    // ComputePipeline
    //--------------------------------------------------------------------------------------

    /// <summary>
    /// Creates the resource.
    /// This is split out because two paths need to be able to create a compute pipeline resource: createComputePipeline and onShaderModuleReload.
    /// </summary>
    bool createComputePipelineResource(ResourceManager& resources, RendererContext* context, ComputePipelineResource& resource, ComputePipelineDescriptor const& descriptor)
    {
        // ---- Shader Stage
        // Reuse helpers from the graphics pipeline where possible (hence the 7 element array).

        uint32_t shaderStageCount = 0u;
        std::array<VkPipelineShaderStageCreateInfo, 7u> shaderStages;
        PipelineLayoutDescriptorCreateInfo pipelineLayoutDescriptorCreateInfo{};
        SpecConstantData specConstantData{};

        createVkSpecializationInfo(descriptor.specializationConstants, specConstantData);
        createPipelineShaderStageCreateInfo(resources.getShaderModule(descriptor.compute.handle), descriptor.compute, shaderStages, shaderStageCount, pipelineLayoutDescriptorCreateInfo, specConstantData.vkSpecConstants);

        if (shaderStageCount != 1u)
        {
            logError("Failed to create Vulkan Compute Pipeline: missing or invalid compute shader '", descriptor.compute.entryPoint, "'");
            return false;
        }

        // ---- Pipeline Layout

        const VkPipelineLayout vkPipelineLayout = createVkPipelineLayout(resources, pipelineLayoutDescriptorCreateInfo, resource.pipeline);

        if (vkPipelineLayout == VK_NULL_HANDLE)
        {
            logError("Failed to create Vulkan Compute Pipeline due to failure to create pipeline layout");
            return false;
        }

        // ---- Create the pipeline

        const VkComputePipelineCreateInfo vkComputePipelineCreateInfo{
            .sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0u,
            .stage = shaderStages[0],
            .layout = resource.pipeline.vkPipelineLayout,
            .basePipelineHandle = VK_NULL_HANDLE,
            .basePipelineIndex = -1
        };

        const VkResult createComputePipelineResult = vkCreateComputePipelines(context->device.vkDevice, context->device.vkPipelineCache, 1u, &vkComputePipelineCreateInfo, nullptr, &resource.pipeline.vkPipeline);

        if (createComputePipelineResult != VK_SUCCESS)
        {
            logError("Failed to create Vulkan Compute Pipeline with result ", createComputePipelineResult);
            return false;
        }

        resource.pipeline.vkPipelineLayout = vkPipelineLayout;

        return true;
    }

    ComputePipelineHandle ResourceManager::createComputePipeline(ComputePipelineDescriptor const& descriptor) noexcept
    {
        ComputePipelineResource resource{};
        ComputePipelineHandle handle{};

        if (createComputePipelineResource(*this, m_pContext, resource, descriptor))
        {
            resource.descriptor = descriptor;
            handle = m_computePipelinePool.create(resource);
            m_shaderModuleReferenceMap.onComputePipelineAdded(this, m_computePipelinePool.get(handle));
        }
        else
        {
            logError("Error creating Vulkan Compute Pipeline");
        }

        return handle;
    }

    ComputePipelineResource* ResourceManager::getComputePipeline(ComputePipelineHandle handle) noexcept
    {
        return m_computePipelinePool.get(handle);
    }

    void ResourceManager::destroyComputePipeline(ComputePipelineHandle handle) noexcept
    {
        ComputePipelineResource* resource = m_computePipelinePool.get(handle);

        if (resource != nullptr)
        {
            // Unmap before the pool destroys the slot as the map holds raw pointers into the pool.
            m_shaderModuleReferenceMap.onComputePipelineDestroyed(this, resource);

            if (resource->pipeline.vkPipeline != VK_NULL_HANDLE)
            {
                vkDestroyPipeline(m_pContext->device.vkDevice, resource->pipeline.vkPipeline, nullptr);
            }

            m_computePipelinePool.destroy(handle);
        }
    }

    //--------------------------------------------------------------------------------------
    // GraphicsPipeline
    //--------------------------------------------------------------------------------------

    VkPipelineVertexInputStateCreateInfo createVertexInputStateCreateInfo(VertexInputState const& vertexInput, std::vector<VkVertexInputBindingDescription>& bindingDescriptions, std::vector<VkVertexInputAttributeDescription>& attributeDescriptions)
    {
        bindingDescriptions.reserve(vertexInput.bindings.size());
        attributeDescriptions.reserve(vertexInput.attributes.size());

        for (auto& vertexBinding : vertexInput.bindings)
        {
            bindingDescriptions.push_back(VkVertexInputBindingDescription{
                .binding = vertexBinding.binding,
                .stride = vertexBinding.stride,
                .inputRate = toVkVertexInputRate(vertexBinding.rate)
                });
        }

        for (auto& vertexAttribute : vertexInput.attributes)
        {
            attributeDescriptions.push_back(VkVertexInputAttributeDescription{
                .location = vertexAttribute.location,
                .binding = vertexAttribute.binding,
                .format = toVkFormat(vertexAttribute.format),
                .offset = vertexAttribute.offset
                });
        }

        return VkPipelineVertexInputStateCreateInfo {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .vertexBindingDescriptionCount = static_cast<uint32_t>(bindingDescriptions.size()),
            .pVertexBindingDescriptions = bindingDescriptions.data(),
            .vertexAttributeDescriptionCount = static_cast<uint32_t>(attributeDescriptions.size()),
            .pVertexAttributeDescriptions = attributeDescriptions.data()
        };
    }

    /// <summary>
    /// Creates the resource.
    /// This is split out because two paths need to be able to create a graphics pipeline resource: createGraphicsPipeline and onShaderModuleReload.
    /// </summary>
    /// <param name="context"></param>
    /// <param name="resource"></param>
    /// <param name="descriptor"></param>
    /// <returns></returns>
    bool createGraphicsPipelineResource(ResourceManager& resources, RendererContext* context, GraphicsPipelineResource& resource, GraphicsPipelineDescriptor const& descriptor)
    {
        uint32_t shaderStageCount = 0;
        std::array<VkPipelineShaderStageCreateInfo, 7> shaderStages;
        PipelineLayoutDescriptorCreateInfo pipelineLayoutDescriptorCreateInfo{};        // used later, but everything we need to make it is retrieved now.
        SpecConstantData specConstantData{};

        createVkSpecializationInfo(descriptor.specializationConstants, specConstantData);

        createPipelineShaderStageCreateInfo(resources.getShaderModule(descriptor.vertex.handle), descriptor.vertex, shaderStages, shaderStageCount, pipelineLayoutDescriptorCreateInfo, specConstantData.vkSpecConstants);
        createPipelineShaderStageCreateInfo(resources.getShaderModule(descriptor.fragment.handle), descriptor.fragment, shaderStages, shaderStageCount, pipelineLayoutDescriptorCreateInfo, specConstantData.vkSpecConstants);
        createPipelineShaderStageCreateInfo(resources.getShaderModule(descriptor.geometry.handle), descriptor.geometry, shaderStages, shaderStageCount, pipelineLayoutDescriptorCreateInfo, specConstantData.vkSpecConstants);
        createPipelineShaderStageCreateInfo(resources.getShaderModule(descriptor.tessellationEvaluation.handle), descriptor.tessellationEvaluation, shaderStages, shaderStageCount, pipelineLayoutDescriptorCreateInfo, specConstantData.vkSpecConstants);
        createPipelineShaderStageCreateInfo(resources.getShaderModule(descriptor.tessellationControl.handle), descriptor.tessellationControl, shaderStages, shaderStageCount, pipelineLayoutDescriptorCreateInfo, specConstantData.vkSpecConstants);
        createPipelineShaderStageCreateInfo(resources.getShaderModule(descriptor.mesh.handle), descriptor.mesh, shaderStages, shaderStageCount, pipelineLayoutDescriptorCreateInfo, specConstantData.vkSpecConstants);
        createPipelineShaderStageCreateInfo(resources.getShaderModule(descriptor.task.handle), descriptor.task, shaderStages, shaderStageCount, pipelineLayoutDescriptorCreateInfo, specConstantData.vkSpecConstants);

        // ---- Vertex Input

        std::vector<VkVertexInputBindingDescription> vertexInputBindingDescriptions;
        std::vector<VkVertexInputAttributeDescription> vertexInputAttributeDescriptions;

        const VkPipelineVertexInputStateCreateInfo vertexInputCreateInfo = createVertexInputStateCreateInfo(descriptor.vertexInput, vertexInputBindingDescriptions, vertexInputAttributeDescriptions);

        // ---- Input Assembly

        const VkPipelineInputAssemblyStateCreateInfo inputAssemblyStateCreateInfo{
            .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .topology = toVkPrimitiveTopology(descriptor.inputAssembly.topology),
            .primitiveRestartEnable = descriptor.inputAssembly.primitiveRestartEnabled
        };

        // ---- Tessellation State

        const VkPipelineTessellationStateCreateInfo tessellationStateCreateInfo{
            .sType = VK_STRUCTURE_TYPE_PIPELINE_TESSELLATION_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .patchControlPoints = (descriptor.tessellation.has_value() ? descriptor.tessellation->patchControlPoints : 0)
        };

        // ---- Rasterization State

        const VkPipelineRasterizationStateCreateInfo rasterizationStateCreateInfo{
            .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .depthClampEnable = descriptor.rasterization.depthClampEnabled,
            .rasterizerDiscardEnable = descriptor.rasterization.rasterizerDiscardEnabled,
            .polygonMode = toVkPolygonMode(descriptor.rasterization.polygonMode),
            .cullMode = toVkCullModeFlag(descriptor.rasterization.cullMode),
            .frontFace = toVkFrontFace(descriptor.rasterization.frontFace),
            .depthBiasEnable = descriptor.rasterization.depthBiasEnabled,
            .depthBiasConstantFactor = descriptor.rasterization.depthBiasConstantFactor,
            .depthBiasClamp = descriptor.rasterization.depthBiasClamp,
            .depthBiasSlopeFactor = descriptor.rasterization.depthBiasSlopeFactor,
            .lineWidth = descriptor.rasterization.lineWidth
        };

        // ---- Multisample State

        const VkPipelineMultisampleStateCreateInfo multisampleStateCreateInfo{
            .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .rasterizationSamples = static_cast<VkSampleCountFlagBits>(toVkSampleCountFlag(descriptor.multisample.sampleCount)),
            .sampleShadingEnable = descriptor.multisample.sampleShadingEnabled,
            .minSampleShading = descriptor.multisample.minSampleShading,
            .pSampleMask = nullptr,     // not supported yet
            .alphaToCoverageEnable = descriptor.multisample.alphaToCoverageEnabled,
            .alphaToOneEnable = descriptor.multisample.alphaToOneEnabled
        };

        // ---- Depth Stencil State

        const VkPipelineDepthStencilStateCreateInfo depthStencilStateCreateInfo{
            .sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .depthTestEnable = descriptor.depthStencil.depthState.depthTestEnabled,
            .depthWriteEnable = descriptor.depthStencil.depthState.depthWriteEnabled,
            .depthCompareOp = toVkCompareOp(descriptor.depthStencil.depthState.compareOp),
            .depthBoundsTestEnable = descriptor.depthStencil.depthState.depthBoundsTestEnabled,
            .stencilTestEnable = descriptor.depthStencil.stencilState.stencilTestEnabled,
            .front = VkStencilOpState {
                    .failOp = toVkStencilOp(descriptor.depthStencil.stencilState.frontStencilState.failOp),
                    .passOp = toVkStencilOp(descriptor.depthStencil.stencilState.frontStencilState.passOp),
                    .depthFailOp = toVkStencilOp(descriptor.depthStencil.stencilState.frontStencilState.depthFailOp),
                    .compareOp = toVkCompareOp(descriptor.depthStencil.stencilState.frontStencilState.compareOp),
                    .compareMask = descriptor.depthStencil.stencilState.frontStencilState.compareMask,
                    .writeMask = descriptor.depthStencil.stencilState.frontStencilState.writeMask,
                    .reference = descriptor.depthStencil.stencilState.frontStencilState.reference
                },
            .back = VkStencilOpState {
                    .failOp = toVkStencilOp(descriptor.depthStencil.stencilState.backStencilState.failOp),
                    .passOp = toVkStencilOp(descriptor.depthStencil.stencilState.backStencilState.passOp),
                    .depthFailOp = toVkStencilOp(descriptor.depthStencil.stencilState.backStencilState.depthFailOp),
                    .compareOp = toVkCompareOp(descriptor.depthStencil.stencilState.backStencilState.compareOp),
                    .compareMask = descriptor.depthStencil.stencilState.backStencilState.compareMask,
                    .writeMask = descriptor.depthStencil.stencilState.backStencilState.writeMask,
                    .reference = descriptor.depthStencil.stencilState.backStencilState.reference
                },
            .minDepthBounds = descriptor.depthStencil.depthState.minDepthBounds,
            .maxDepthBounds = descriptor.depthStencil.depthState.maxDepthBounds
        };

        // ---- Color Blend State

        std::vector<VkPipelineColorBlendAttachmentState> colorBlendAttachmentStates;
        colorBlendAttachmentStates.reserve(descriptor.colorBlend.colorAttachmentBlendStates.size());

        for (auto& colorBlendAttachment : descriptor.colorBlend.colorAttachmentBlendStates)
        {
            colorBlendAttachmentStates.push_back(VkPipelineColorBlendAttachmentState{
                .blendEnable = colorBlendAttachment.attachmentBlendEnabled,
                .srcColorBlendFactor = toVkBlendFactor(colorBlendAttachment.srcColorBlendFactor),
                .dstColorBlendFactor = toVkBlendFactor(colorBlendAttachment.dstColorBlendFactor),
                .colorBlendOp = toVkBlendOp(colorBlendAttachment.colorBlendOp),
                .srcAlphaBlendFactor = toVkBlendFactor(colorBlendAttachment.srcAlphaBlendFactor),
                .dstAlphaBlendFactor = toVkBlendFactor(colorBlendAttachment.dstAlphaBlendFactor),
                .alphaBlendOp = toVkBlendOp(colorBlendAttachment.alphaBlendOp),
                .colorWriteMask = toVkColorComponentFlag(colorBlendAttachment.colorWriteMask)
                });
        }

        const VkPipelineColorBlendStateCreateInfo colorBlendStateCreateInfo{
            .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .logicOpEnable = descriptor.colorBlend.logicOpEnabled,
            .logicOp = toVkLogicOp(descriptor.colorBlend.logicOp),
            .attachmentCount = static_cast<uint32_t>(colorBlendAttachmentStates.size()),
            .pAttachments = colorBlendAttachmentStates.data(),
            .blendConstants = {
                descriptor.colorBlend.blendConstants[0],
                descriptor.colorBlend.blendConstants[1],
                descriptor.colorBlend.blendConstants[2],
                descriptor.colorBlend.blendConstants[3]
            }
        };

        // ---- Dynamic State

        std::vector<VkDynamicState> dynamicStates;
        dynamicStates.reserve(descriptor.dynamicState.states.size() + 2);

        // These dynamic states are always enabled for LITL
        dynamicStates.push_back(VK_DYNAMIC_STATE_VIEWPORT_WITH_COUNT);      // dynamically modify both viewport data AND number of viewports
        dynamicStates.push_back(VK_DYNAMIC_STATE_SCISSOR_WITH_COUNT);

        for (auto dynamicState : descriptor.dynamicState.states)
        {
            dynamicStates.push_back(toVkDynamicState(dynamicState));
        }

        const VkPipelineDynamicStateCreateInfo dynamicStateCreateInfo{
            .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .dynamicStateCount = static_cast<uint32_t>(dynamicStates.size()),
            .pDynamicStates = dynamicStates.data()
        };

        // ---- Pipeline Layout

        const VkPipelineLayout vkPipelineLayout = createVkPipelineLayout(resources, pipelineLayoutDescriptorCreateInfo, resource.pipeline);

        if (vkPipelineLayout == VK_NULL_HANDLE)
        {
            logError("Failed to create Vulkan Graphics Pipeline due to failure to create pipeline layout");
            return false;
        }

        // ---- Rendering Info

        std::vector<VkFormat> colorAttachmentFormats;
        colorAttachmentFormats.reserve(descriptor.renderTargets.colorAttachmentCount);

        for (uint32_t i = 0u; i < descriptor.renderTargets.colorAttachmentCount; ++i)
        {
            colorAttachmentFormats.push_back(toVkFormat(descriptor.renderTargets.colorAttachments[i]));
        }

        const VkPipelineRenderingCreateInfo pipelineRenderingCreateInfo{
            .sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
            .pNext = nullptr,
            .viewMask = descriptor.renderTargets.viewMask,           // must match the view mask provided in vkCmdBeginRendering
            .colorAttachmentCount = descriptor.renderTargets.colorAttachmentCount,
            .pColorAttachmentFormats = colorAttachmentFormats.data(),
            .depthAttachmentFormat = toVkFormat(descriptor.renderTargets.depthFormat),
            .stencilAttachmentFormat = toVkFormat(descriptor.renderTargets.stencilFormat)
        };

        // ---- Create the Graphics Pipeline

        /**
         * Note on structure below, several of the provided substructs can be VK_NULL_HANDLE with the following conditions:
         *
         *     .pInputAssemblyState -> NULL if `PRIMITIVE_RESTART_ENABLE` + `PRIMITIVE_TOPOLOGY` (and `dynamicPrimitiveTopologyUnrestricted == VK_TRUE`)
         *     .pTessellationState  -> NULL if `PATCH_CONTROL_POINTS_EXT`
         *     .pViewportState      -> NULL if `VIEWPORT_WITH_COUNT` + `SCISSOR_WITH_COUNT`
         *     .pMultisampleState   -> NULL if `RASTERIZATION_SAMPLES_EXT` + `SAMPLE_MASK_EXT` + `LPHA_TO_COVERAGE_ENABLE_EXT` (+ `ALPHA_TO_ONE_ENABLE_EXT` if `alphaToOne` feature on)
         *     .pDepthStencilState  -> NULL if full set of `DEPTH_TEST_ENABLE`/`DEPTH_WRITE_ENABLE`/`DEPTH_COMPARE_OP`/`DEPTH_BOUNDS_TEST_ENABLE`/`STENCIL_TEST_ENABLE`/`STENCIL_OP` (+ `DEPTH_BOUNDS`)
         */

        const VkGraphicsPipelineCreateInfo createInfo{
            .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
            .pNext = &pipelineRenderingCreateInfo,
            .flags = 0,
            .stageCount = shaderStageCount,
            .pStages = shaderStages.data(),
            .pVertexInputState = &vertexInputCreateInfo,
            .pInputAssemblyState = &inputAssemblyStateCreateInfo,
            .pTessellationState = (descriptor.tessellation.has_value() ? &tessellationStateCreateInfo : nullptr),
            .pViewportState = nullptr,          // not used. viewport is supplied at draw time and not baked into the graphics pipeline
            .pRasterizationState = &rasterizationStateCreateInfo,
            .pMultisampleState = &multisampleStateCreateInfo,
            .pDepthStencilState = &depthStencilStateCreateInfo,
            .pColorBlendState = &colorBlendStateCreateInfo,
            .pDynamicState = &dynamicStateCreateInfo,
            .layout = vkPipelineLayout,
            .renderPass = nullptr,              // not used with dynamic rendering
            .subpass = 0,                       // not used with dynamic rendering
            .basePipelineHandle = nullptr,      // not used yet
            .basePipelineIndex = -1             // not used yet
        };

        const VkResult result = vkCreateGraphicsPipelines(context->device.vkDevice, context->device.vkPipelineCache, 1, &createInfo, nullptr, &resource.pipeline.vkPipeline);

        if (result != VK_SUCCESS)
        {
            logError("Failed to create Vulkan Graphics Pipeline with result ", result);
            return false;
        }

        resource.pipeline.vkPipelineLayout = vkPipelineLayout;

        return true;
    }

    GraphicsPipelineHandle ResourceManager::createGraphicsPipeline(GraphicsPipelineDescriptor const& descriptor) noexcept
    {
        GraphicsPipelineResource resource{};
        GraphicsPipelineHandle handle{};

        if (createGraphicsPipelineResource(*this, m_pContext, resource, descriptor) == true)
        {
            resource.descriptor = descriptor;
            handle = m_graphicsPipelinePool.create(resource);

            m_shaderModuleReferenceMap.onGraphicsPipelineAdded(this, m_graphicsPipelinePool.get(handle));
        }
        else
        {
            logError("Error creating Vulkan Graphics Pipeline");
        }

        return handle;
    }

    GraphicsPipelineResource* ResourceManager::getGraphicsPipeline(GraphicsPipelineHandle handle) noexcept
    {
        return m_graphicsPipelinePool.get(handle);
    }

    void ResourceManager::destroyGraphicsPipeline(GraphicsPipelineHandle handle) noexcept
    {
        GraphicsPipelineResource* resource = m_graphicsPipelinePool.get(handle);

        if (resource != nullptr)
        {
            m_shaderModuleReferenceMap.onGraphicsPipelineDestroyed(this, resource);

            if (resource->pipeline.vkPipeline != VK_NULL_HANDLE)
            {
                vkDestroyPipeline(m_pContext->device.vkDevice, resource->pipeline.vkPipeline, nullptr);
            }

            m_graphicsPipelinePool.destroy(handle);
        }
    }

    //--------------------------------------------------------------------------------------
    // Sampler
    //--------------------------------------------------------------------------------------

    float toMaxAnisotropy(SamplerAnisotropy anisotropy)
    {
        switch (anisotropy)
        {
        case SamplerAnisotropy::X2:
            return 2.0f;

        case SamplerAnisotropy::X4:
            return 4.0f;

        case SamplerAnisotropy::X8:
            return 8.0f;

        case SamplerAnisotropy::X16:
            return 16.0f;

        case SamplerAnisotropy::Off:
        default:
            return 0.0f;
        }
    }

    SamplerHandle ResourceManager::createSampler(SamplerDescriptor const& descriptor) noexcept
    {
        SamplerCacheKey samplerKey = m_samplerCache.hashSampler(descriptor);
        SamplerHandle cachedSampler = m_samplerCache.getSampler(samplerKey);

        if (cachedSampler.isValid())
        {
            // Already exists based on the descriptor.
            return cachedSampler;
        }

        SamplerResource resource{
            .descriptor = descriptor
        };

        const VkSamplerCreateInfo createInfo{
            .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
            .magFilter = toVkFilter(descriptor.magFilter),
            .minFilter = toVkFilter(descriptor.minFilter),
            .mipmapMode = toVkSamplerMipmapMode(descriptor.mipFilter),
            .addressModeU = toVkSamplerAddressMode(descriptor.addressU),
            .addressModeV = toVkSamplerAddressMode(descriptor.addressV),
            .addressModeW = toVkSamplerAddressMode(descriptor.addressW),
            .mipLodBias = descriptor.lodBias,
            .anisotropyEnable = (descriptor.anisotropy == SamplerAnisotropy::Off ? VK_FALSE : VK_TRUE),
            .maxAnisotropy = (litl::min)(m_pContext->device.maxAnisotropy, toMaxAnisotropy(descriptor.anisotropy)),
            .compareEnable = (descriptor.compareOp.has_value() ? VK_TRUE : VK_FALSE),
            .compareOp = (descriptor.compareOp.has_value() ? toVkCompareOp(descriptor.compareOp.value()) : VK_COMPARE_OP_NEVER),
            .minLod = descriptor.minLod,
            .maxLod = descriptor.maxLod,
            .borderColor = toVkBorderColor(descriptor.border),
            .unnormalizedCoordinates = VK_FALSE
        };

        const VkResult createResult = vkCreateSampler(m_pContext->device.vkDevice, &createInfo, nullptr, &resource.vkSampler);

        if (createResult != VK_SUCCESS)
        {
            logError("Failed to create Vulkan Graphics Sampler with result ", createResult);
            return {};
        }

        SamplerHandle samplerHandle = m_samplerPool.create(resource);
        m_samplerCache.setSampler(samplerKey, samplerHandle);

        return samplerHandle;
    }

    SamplerResource* ResourceManager::getSampler(SamplerHandle handle) noexcept
    {
        return m_samplerPool.get(handle);
    }

    void ResourceManager::destroySampler(SamplerHandle handle) noexcept
    {
        SamplerResource* resource = m_samplerPool.get(handle);

        if (resource != nullptr)
        {
            if (resource->vkSampler != VK_NULL_HANDLE)
            {
                vkDestroySampler(m_pContext->device.vkDevice, resource->vkSampler, nullptr);
            }

            m_samplerCache.removeSampler(handle);
            m_samplerPool.destroy(handle);
        }
    }

    //--------------------------------------------------------------------------------------
    // ShaderModule
    //--------------------------------------------------------------------------------------

    ShaderModuleHandle ResourceManager::getShaderModuleHandle(StringId resourceId) const noexcept
    {
        auto find = m_shaderModuleMap.find(resourceId);

        if (find != m_shaderModuleMap.end())
        {
            return find->second;
        }

        return {};
    }

    /// <summary>
    /// Creates the resource.
    /// This is split out because two paths need to be able to create a shader resource: createShaderModule and onShaderModuleReload.
    /// </summary>
    /// <param name="context"></param>
    /// <param name="resource"></param>
    /// <param name="descriptor"></param>
    /// <returns></returns>
    bool createShaderModuleResource(RendererContext* context, ShaderModuleResource& resource, ShaderModuleDescriptor const& descriptor) noexcept
    {
        if (descriptor.resource.empty())
        {
            logError("Empty resource name provided to Vulkan ShaderModule creation");
            return false;
        }

        if (descriptor.bytes.empty())
        {
            logError("Empty bytecode blob provided to Vulkan ShaderModule creation for resource '", descriptor.resource, "'");
            return false;
        }

        const VkShaderModuleCreateInfo shaderModuleInfo{
            .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
            .codeSize = descriptor.bytes.size(),
            .pCode = reinterpret_cast<uint32_t const*>(descriptor.bytes.data())
        };

        const VkResult result = vkCreateShaderModule(context->device.vkDevice, &shaderModuleInfo, nullptr, &resource.vkShaderModule);

        if (result != VK_SUCCESS)
        {
            logError("Failed to create Vulkan ShaderModule with result ", result);
            return false;
        }

        if (!descriptor.reflection.entryPoints.empty())
        {
            resource.reflection = descriptor.reflection;
        }
        else
        {
            // Ideally the reflection comes from a pre-refleted shader that is imported. But there are times this may not be true. So reflect now.
            auto optReflection = reflectSPIRV(descriptor.bytes);

            if (optReflection.has_value() && optReflection->entryPoints.size() > 0)
            {
                resource.reflection = *optReflection;
            }
            else
            {
                logError("Failed to reflect Vulkan Shader at '", descriptor.resource, "'");
                return false;
            }
        }

        resource.resource = descriptor.resource;
        resource.resourceId = StringId(descriptor.resource);
        resource.spirvHash = hashArray(descriptor.bytes);

        return true;
    }

    ShaderModuleHandle ResourceManager::createShaderModule(ShaderModuleDescriptor const& descriptor) noexcept
    {
        auto resourceStringId = StringId(descriptor.resource);
        ShaderModuleHandle handle = getShaderModuleHandle(resourceStringId);

        if (handle.isValid())
        {
            // Already exists. Did it mean to do a reload?
            return handle;
        }

        ShaderModuleResource resource{
            .resourceId = resourceStringId,
            .resource = descriptor.resource
        };

        if (createShaderModuleResource(m_pContext, resource, descriptor))
        {
            handle = m_shaderModulePool.create(resource);

            // Record in the map
            m_shaderModuleReferenceMap.onShaderModuleAdded(m_shaderModulePool.get(handle));
            m_shaderModuleMap[resourceStringId] = handle;
        }

        return handle;
    }

    ShaderModuleResource* ResourceManager::getShaderModule(ShaderModuleHandle handle) noexcept
    {
        return m_shaderModulePool.get(handle);
    }

    void ResourceManager::destroyShaderModule(ShaderModuleHandle handle) noexcept
    {
        ShaderModuleResource* resource = m_shaderModulePool.get(handle);

        if (resource != nullptr)
        {
            if (resource->vkShaderModule != VK_NULL_HANDLE)
            {
                vkDestroyShaderModule(m_pContext->device.vkDevice, resource->vkShaderModule, nullptr);
            }

            m_shaderModuleReferenceMap.onShaderModuleDestroyed(resource);
            m_shaderModuleMap.erase(resource->resourceId);
            m_shaderModulePool.destroy(handle);
        }
    }

    void ResourceManager::onShaderModuleReload(ShaderModuleDescriptor const& descriptor) noexcept
    {
        auto handle = getShaderModuleHandle(StringId(descriptor.resource));
        auto* resource = getShaderModule(handle);

        if (resource == nullptr)
        {
            // no active shader module matching the descriptor - nothing to reload
            return;
        }

        ShaderModuleResource reloadedResource{};
        auto* destructionQueue = m_pContext->getCurrFrameSyncInfo().destructionQueue.get();

        if (createShaderModuleResource(m_pContext, reloadedResource, descriptor))
        {
            if (reloadedResource.spirvHash == resource->spirvHash)
            {
                // Identical, nothing needs to happen. Destroy the new duplicate module
                destructionQueue->enqueue(reloadedResource.vkShaderModule);
            }
            else
            {
                // Recreate the shader module and any pipelines (both graphics and compute) that reference it.
                // As the renderer library deals only with handles, we simply recreate the underlying resources associated with the handles.

                VkShaderModule oldShaderModule = resource->vkShaderModule;

                resource->vkShaderModule = reloadedResource.vkShaderModule;
                resource->reflection = std::move(reloadedResource.reflection);      // move since 'reloadedResource' is dying anyways
                resource->spirvHash = reloadedResource.spirvHash;

                std::vector<GraphicsPipelineResource*> affectedGraphicsPipelines;
                std::vector<ComputePipelineResource*> affectedComputePipelines;

                m_shaderModuleReferenceMap.getGraphicsPipelinesFor(resource, affectedGraphicsPipelines);
                m_shaderModuleReferenceMap.getComputePipelinesFor(resource, affectedComputePipelines);

                for (auto* graphicsPipelineResource : affectedGraphicsPipelines)
                {
                    // Create to a staged pipeline and only swap on success.
                    GraphicsPipelineResource stagedGraphicsPipeline{};

                    if (createGraphicsPipelineResource(*this, m_pContext, stagedGraphicsPipeline, graphicsPipelineResource->descriptor))
                    {
                        VkPipeline oldGraphicsPipeline = graphicsPipelineResource->pipeline.vkPipeline;
                        graphicsPipelineResource->pipeline.vkPipeline = stagedGraphicsPipeline.pipeline.vkPipeline;
                        destructionQueue->enqueue(oldGraphicsPipeline);
                    }
                    else
                    {
                        logError("Failed to recreate Vulkan Graphics Pipeline following reload of shader at '", descriptor.resource, "'");
                    }
                }

                for (auto* computePipelineResource : affectedComputePipelines)
                {
                    // Create to a staged pipeline and only swap on success.
                    ComputePipelineResource stagedComputePipeline{};

                    if (createComputePipelineResource(*this, m_pContext, stagedComputePipeline, computePipelineResource->descriptor))
                    {
                        VkPipeline oldComputePipeline = computePipelineResource->pipeline.vkPipeline;
                        computePipelineResource->pipeline.vkPipeline = stagedComputePipeline.pipeline.vkPipeline;
                        destructionQueue->enqueue(oldComputePipeline);
                    }
                    else
                    {
                        logError("Failed to recreate Vulkan Compute Pipeline following reload of shader at '", descriptor.resource, "'");
                    }
                }

                destructionQueue->enqueue(oldShaderModule);
            }
        }
        else
        {
            logError("Failed to recreate Vulkan Shader Module following reload of shader at '", descriptor.resource, "'");
        }
    }

    //--------------------------------------------------------------------------------------
    // Texture
    //--------------------------------------------------------------------------------------

    TextureResourceHandle ResourceManager::getTextureHandle(StringId resourceId) const noexcept
    {
        auto find = m_textureMap.find(resourceId);

        if (find != m_textureMap.end())
        {
            return find->second;
        }

        return {};
    }

    namespace
    {
        [[nodiscard]] bool createTextureResource(TextureResource& resource, TextureResourceDescriptor const& descriptor, RendererContext const& context) noexcept
        {
            const VkImageAspectFlags aspectMask = deriveAspectMaskFromFormat(resource.vkFormat);

            if (aspectMask == VkImageAspectFlagBits::VK_IMAGE_ASPECT_NONE)
            {
                // Invalid aspect mask. Early exit.
                logError("Invalid aspect mask for texture ", descriptor.name);
                return false;
            }

            VkImageCreateInfo createImageInfo{
                .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
                .imageType = toVkImageType(descriptor.dimensions),
                .format = resource.vkFormat,
                .extent = resource.vkExtent,
                .mipLevels = descriptor.mipLevels,
                .arrayLayers = descriptor.arrayLayers,
                .samples = static_cast<VkSampleCountFlagBits>(toVkSampleCountFlag(descriptor.sampleCount)),
                .tiling = VK_IMAGE_TILING_OPTIMAL,
                .usage = toVkImageUsageFlags(descriptor.usage),
                .sharingMode = toVkSharingMode(descriptor.sharing),
                .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED
            };

            uint32_t layerCount = descriptor.arrayLayers;

            if (descriptor.isCubeMap)
            {
                // 6 layers = 1 cube map, 18 layers = array of 3 cube maps, etc.
                layerCount = descriptor.arrayLayers / 6u;

                if (descriptor.width != descriptor.height)
                {
                    logError("Failed to create Vulkan image: descriptor specified cube map but dimensions are not square. Width must equal height.");
                    return false;
                }

                if ((descriptor.arrayLayers == 0u) || ((descriptor.arrayLayers % 6u) != 0u))
                {
                    logError("Failed to create Vulkan image: descriptor specified cube map but layer count must be a multiple of 6.");
                    return false;
                }

                createImageInfo.flags |= VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT;
            }

            bool isArray = layerCount > 1u;

            const VmaAllocationCreateInfo allocateInfo{
                .flags = toVmaAllocationCreateFlag(descriptor.memoryUsage),
                .usage = toVmaMemoryUsage(descriptor.memory)
            };

            const VkResult createImageResult = vmaCreateImage(
                context.device.vmaAllocator,
                &createImageInfo,
                &allocateInfo,
                &resource.vkImage,
                &resource.allocation,
                &resource.allocationInfo);

            if (createImageResult != VK_SUCCESS)
            {
                logError("Failed to create Vulkan image with result ", createImageResult);
                return false;
            }

            resource.vkImageSubresourceRange = VkImageSubresourceRange{
                .aspectMask = aspectMask,
                .baseMipLevel = 0u,
                .levelCount = descriptor.mipLevels,
                .baseArrayLayer = 0u,
                .layerCount = descriptor.arrayLayers,
            };

            const VkImageViewCreateInfo createImageViewInfo{
                .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
                .image = resource.vkImage,
                .viewType = toVkImageViewType(descriptor.dimensions, isArray, descriptor.isCubeMap),
                .format = resource.vkFormat,
                .components = { VK_COMPONENT_SWIZZLE_IDENTITY },
                .subresourceRange = resource.vkImageSubresourceRange
            };

            const VkResult createImageViewResult = vkCreateImageView(
                context.device.vkDevice,
                &createImageViewInfo,
                nullptr,
                &resource.vkImageView);

            if (createImageViewResult != VK_SUCCESS)
            {
                logError("Failed to create Vulkan image view with result ", createImageViewResult);
                return false;
            }

            const auto imageLayerCount = descriptor.arrayLayers * descriptor.faceCount;
            const auto hasDepth = dataFormatHasDepth(descriptor.format);
            const auto hasStencil = dataFormatHasStencil(descriptor.format);

            // -----------------------------------------------------------------------------
            // Layer Attachment Views
            // -----------------------------------------------------------------------------

            if ((imageLayerCount > 1u) && (has_any(descriptor.usage, TextureUsageFlagBits::ColorAttachment | TextureUsageFlagBits::DepthStencilAttachment)))
            {
                // Create an attachment view for each layer. This is needed to dynamically render into a specific layer, for example with shadow cascades.
                VkImageViewCreateInfo createLayerAttachViewInfo{
                    .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
                    .image = resource.vkImage,
                    .viewType = VK_IMAGE_VIEW_TYPE_2D,
                    .format = resource.vkFormat,
                    .components = { VK_COMPONENT_SWIZZLE_IDENTITY },
                    .subresourceRange = VkImageSubresourceRange {
                        .aspectMask = aspectMask,
                        .baseMipLevel = 0u,
                        .levelCount = 1u,
                        .baseArrayLayer = 0u,
                        .layerCount = 1u,
                    }
                };

                resource.layerAttachmentViews.resize(imageLayerCount);

                for (uint32_t layer = 0u; layer < imageLayerCount; ++layer)
                {
                    createLayerAttachViewInfo.subresourceRange.baseArrayLayer = layer;

                    const VkResult createLayerAttachViewResult = vkCreateImageView(
                        context.device.vkDevice,
                        &createLayerAttachViewInfo,
                        nullptr,
                        &resource.layerAttachmentViews[layer]);

                    if (createLayerAttachViewResult != VK_SUCCESS)
                    {
                        logError("Failed to create Vulkan image attachment view for layer ", layer, " with result ", createLayerAttachViewResult);
                        return false;
                    }
                }
            }

            // -----------------------------------------------------------------------------
            // Mip Storage Views
            // -----------------------------------------------------------------------------

            if (has_any(descriptor.usage, TextureUsageFlagBits::Storage) && (descriptor.mipLevels > 1u))
            {
                // Create a view for each mip level. This is needed when we are writing to a specific mip level in a texture (example: bloom)
                VkImageViewCreateInfo createMipStorageViewInfo{
                    .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
                    .image = resource.vkImage,
                    .viewType = (descriptor.isArray() || descriptor.isCubeMap) ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D,
                    .format = resource.vkFormat,
                    .components = { VK_COMPONENT_SWIZZLE_IDENTITY },
                    .subresourceRange = VkImageSubresourceRange {
                        .aspectMask = aspectMask,
                        .baseMipLevel = 0u,
                        .levelCount = 1u,
                        .baseArrayLayer = 0u,
                        .layerCount = 1u,
                    }
                };

                resource.mipStorageViews.resize(descriptor.mipLevels);

                for (uint32_t mipLevel = 0u; mipLevel < descriptor.mipLevels; ++mipLevel)
                {
                    createMipStorageViewInfo.subresourceRange.baseMipLevel = mipLevel;

                    const VkResult createMipStorageViewResult = vkCreateImageView(
                        context.device.vkDevice,
                        &createMipStorageViewInfo,
                        nullptr,
                        &resource.mipStorageViews[mipLevel]);

                    if (createMipStorageViewResult != VK_SUCCESS)
                    {
                        logError("Failed to create Vulkan image mip storage view for mip ", mipLevel, " with result ", createMipStorageViewResult);
                        return false;
                    }
                }
            }

            // -----------------------------------------------------------------------------
            // Sampled Image View
            // -----------------------------------------------------------------------------

            if (hasDepth && hasStencil && has_any(descriptor.usage, TextureUsageFlagBits::Sampled))
            {
                // A depth-stencil can not sample from both depth and stencil together. 
                // It needs a separate view that targets one or the other. So create one that targets the depth.
                VkImageSubresourceRange depthOnlySubresourceRange = resource.vkImageSubresourceRange;
                depthOnlySubresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;

                const VkImageViewCreateInfo createDepthOnlySampleViewInfo{
                    .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
                    .image = resource.vkImage,
                    .viewType = createImageViewInfo.viewType,
                    .format = resource.vkFormat,
                    .components = { VK_COMPONENT_SWIZZLE_IDENTITY },
                    .subresourceRange = depthOnlySubresourceRange
                };

                const VkResult createDepthOnlySampleViewResult = vkCreateImageView(
                    context.device.vkDevice,
                    &createDepthOnlySampleViewInfo,
                    nullptr,
                    &resource.vkSampledImageView);

                if (createDepthOnlySampleViewResult != VK_SUCCESS)
                {
                    logError("Failed to create Vulkan depth-only sample view with result ", createDepthOnlySampleViewResult);
                    return false;
                }
            }

            resource.memoryMap.persistent = resource.allocationInfo.pMappedData;

            return true;
        }

        void destroyTextureResources(TextureResource& resource, RendererContext const& context) noexcept
        {
            if (resource.vkImageView != VK_NULL_HANDLE)
            {
                vkDestroyImageView(context.device.vkDevice, resource.vkImageView, nullptr);
                resource.vkImageView = VK_NULL_HANDLE;
            }

            if (resource.vkSampledImageView != VK_NULL_HANDLE)
            {
                vkDestroyImageView(context.device.vkDevice, resource.vkSampledImageView, nullptr);
                resource.vkSampledImageView = VK_NULL_HANDLE;
            }

            for (auto attachmentImageView : resource.layerAttachmentViews)
            {
                if (attachmentImageView != VK_NULL_HANDLE)
                {
                    vkDestroyImageView(context.device.vkDevice, attachmentImageView, nullptr);
                }
            }

            resource.layerAttachmentViews.clear();

            for (auto mipStorageView : resource.mipStorageViews)
            {
                if (mipStorageView != VK_NULL_HANDLE)
                {
                    vkDestroyImageView(context.device.vkDevice, mipStorageView, nullptr);
                }
            }

            resource.mipStorageViews.clear();

            if (resource.vkImage != VK_NULL_HANDLE)
            {
                vmaDestroyImage(context.device.vmaAllocator, resource.vkImage, resource.allocation);
                resource.vkImage = VK_NULL_HANDLE;
            }
        }
    }

    TextureResourceHandle ResourceManager::createTexture(TextureResourceDescriptor const& descriptor) noexcept
    {
        auto name = generateResourceId<TextureResource>(descriptor.name, "Texture");
        auto nameId = StringId(name);

        if (descriptor.name.length() > 0)
        {
            auto existingHandle = getTextureHandle(nameId);

            if (existingHandle.isValid())
            {
                // Already exists. Did it mean to do a reload?
                return existingHandle;
            }
        }

        TextureResource resource{
            .vkFormat = toVkFormat(descriptor.format),
            .vkExtent = VkExtent3D {
                .width = descriptor.width,
                .height = descriptor.height,
                .depth = descriptor.depth
            },
            .id = nameId,
            .descriptor = descriptor
        };

        resource.descriptor.name = name;

        if (createTextureResource(resource, descriptor, *m_pContext))
        {
            auto textureHandle = m_texturePool.create(resource);
            auto* textureResource = m_texturePool.get(textureHandle);

            if (textureResource == nullptr)
            {
                logError("Failed to retrieve Vulkan Texture Resource on new handle. Pool exhaustion.");
                return textureHandle;
            }

            m_textureMap[nameId] = textureHandle;

            if (descriptor.residesInTextureTable)
            {
                if (descriptor.textureTableIndexOverride.has_value())
                {
                    if (m_pContext->textureTable.update(descriptor.textureTableIndexOverride.value(), textureHandle, descriptor.isArray(), descriptor.isCubeMap))
                    {
                        textureResource->textureTableSlot = descriptor.textureTableIndexOverride.value();
                    }
                    else
                    {
                        logError("Failed to acquire slot ", descriptor.textureTableIndexOverride.value(), " for new Texture resource '", textureResource->descriptor.name, "' in Vulkan texture table.");
                    }
                }
                else
                {
                    textureResource->textureTableSlot = m_pContext->textureTable.acquire(textureHandle, descriptor.isArray(), descriptor.isCubeMap);
                }

                if (textureResource->textureTableSlot == constants::uint32_null_index)
                {
                    logError("Failed to acquire slot for new Texture resource '", textureResource->descriptor.name, "' in Vulkan texture table.");
                }
            }

            return textureHandle;
        }
        else
        {
            logError("Failed to create Vulkan texture resource '", resource.descriptor.name, "'");
            destroyTextureResources(resource, *m_pContext);
            return {};
        }
    }

    TextureResource* ResourceManager::getTexture(TextureResourceHandle handle) noexcept
    {
        return m_texturePool.get(handle);
    }

    void ResourceManager::destroyTexture(TextureResourceHandle handle) noexcept
    {
        TextureResource* resource = m_texturePool.get(handle);

        if (resource != nullptr)
        {
            // Normally already released by deferDestroyTexture. Still needed for immediate destruction (teardown, swapchain recreation).
            releaseTextureTableSlot(*resource, handle);
            destroyTextureResources(*resource, *m_pContext);

            m_textureMap.erase(resource->id);
            m_texturePool.destroy(handle);
        }
    }

    void ResourceManager::deferDestroyTexture(TextureResourceHandle handle) noexcept
    {
        if (!handle.isValid())
        {
            return;
        }

        // Release the texture table slot now rather than when the image is destroyed. The table only rewrites each frame-in-flight
        // set once that set is safe, so frames still in flight keep sampling the old image until they finish, and by the time the
        // destruction queue frees the image (framesInFlight frames from now) every set has moved on to the fallback or a new owner.
        TextureResource* resource = m_texturePool.get(handle);

        if (resource != nullptr)
        {
            releaseTextureTableSlot(*resource, handle);
        }

        m_pContext->getCurrFrameSyncInfo().destructionQueue->enqueue(handle);
    }

    void ResourceManager::releaseTextureTableSlot(TextureResource& resource, TextureResourceHandle handle) noexcept
    {
        if (resource.textureTableSlot == constants::uint32_null_index)
        {
            return;
        }

        // release() is a no-op when the slot has since been handed to another texture (e.g. a resize that kept the slot).
        if (!m_pContext->textureTable.release(resource.textureTableSlot, handle, resource.descriptor.isArray(), resource.descriptor.isCubeMap))
        {
            logError("Failed to release TextureResource from Vulkan texture table at slot ", resource.textureTableSlot);
        }

        resource.textureTableSlot = constants::uint32_null_index;
    }

    void ResourceManager::onTextureReload(TextureResourceDescriptor const& descriptor) noexcept
    {
        auto handle = getTextureHandle(StringId(descriptor.name));

        if (!handle.isValid())
        {
            return;
        }

        // ... todo ...
    }

    //--------------------------------------------------------------------------------------
    // Pipeline Layout
    //--------------------------------------------------------------------------------------

    VkDescriptorSetLayout ResourceManager::getOrCreateSetLayout(DescriptorSetLayoutDesc const& descriptorSetLayoutDesc, uint32_t setIndex) noexcept
    {
        return m_pipelineLayoutCache.getOrCreateSetLayout(descriptorSetLayoutDesc, setIndex);
    }

    VkPipelineLayout ResourceManager::getOrCreatePipelineLayout(PipelineLayoutDescriptor const& pipelineLayoutDesc) noexcept
    {
        return m_pipelineLayoutCache.getOrCreatePipelineLayout(pipelineLayoutDesc);
    }
}