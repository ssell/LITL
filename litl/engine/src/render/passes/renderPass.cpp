#include <optional>

#include "litl-core/assert.hpp"
#include "litl-core/services/serviceProvider.hpp"
#include "litl-renderer/renderer.hpp"
#include "litl-engine/render/passes/renderPass.hpp"
#include "litl-engine/render/renderManager.hpp"
#include "litl-engine/objects/objectPool.hpp"

namespace litl
{
    void RenderPass::setup(ServiceProvider& services, RenderManager& renderManager, ObjectPool& objectPool) noexcept
    {
        m_pRenderManager = &renderManager;
        m_pRenderer = renderManager.getRenderer();
        m_pObjectPool = &objectPool;
    }

    void RenderPass::destroy() noexcept
    {

    }

    bool RenderPass::compileRenderList(std::span<RenderableEntity const> entities) noexcept
    {
        m_renderPassItems.clear();

        if (entities.empty())
        {
            return false;
        }

        std::optional<MeshHandle> currMeshHandle{ std::nullopt };
        std::optional<MaterialHandle> currMaterialHandle{ std::nullopt };
        std::optional<uint32_t> currFirstIndex{ std::nullopt };
        std::optional<uint32_t> currIndexCount{ std::nullopt };
        bool isRunOpen{ false };            // True while the last item is still collecting instances

        //std::optional<MaterialBindingsHandle> currMaterialBindingsHandle{ std::nullopt };

        for (uint32_t i = 0u; i < static_cast<uint32_t>(entities.size()); ++i)
        {
            auto& renderableEntity = entities[i];

            if (currMeshHandle.has_value() && (*currMeshHandle == renderableEntity.meshRef.handle) &&
                currMaterialHandle.has_value() && (*currMaterialHandle == renderableEntity.materialRef.handle) &&
                currFirstIndex.has_value() && (*currFirstIndex == renderableEntity.firstIndex) &&
                currIndexCount.has_value() && (*currIndexCount == renderableEntity.indexCount))
            {
                // Same bound (sub)mesh and material(s)
                continue;
            }

            if (isRunOpen)
            {
                m_renderPassItems.back().instanceCount = i - m_renderPassItems.back().instanceOffset;
            }

            isRunOpen = createRenderPassItems(renderableEntity, i);

            if (isRunOpen)
            {
                currMeshHandle = renderableEntity.meshRef.handle;
                currMaterialHandle = renderableEntity.materialRef.handle;
                currFirstIndex = renderableEntity.firstIndex;
                currIndexCount = renderableEntity.indexCount;
            }
            else
            {
                // Rejected (e.g. material not valid for this pass). Its instance must not be drawn, so the next entity always starts a new item.
                currMeshHandle.reset();
            }
        }

        if (m_renderPassItems.empty())
        {
            return false;
        }

        if (isRunOpen)
        {
            m_renderPassItems.back().instanceCount = static_cast<uint32_t>(entities.size()) - m_renderPassItems.back().instanceOffset;    // Update instance count for the last drawable item
        }

        return true;
    }

    bool RenderPass::createRenderPassItems(RenderableEntity entity, uint32_t instanceOffset) noexcept
    {
        auto* mesh = m_pObjectPool->getMesh(entity.meshRef.handle);

        if (mesh == nullptr)
        {
            return false;
        }

        auto& meshDescriptor = mesh->getDescriptor();

        if (entity.firstIndex >= meshDescriptor.indexInfo.indexCount)
        {
            return false;
        }

        auto* material = m_pObjectPool->getMaterial(entity.materialRef.handle);

        if ((material == nullptr) || !isValidRenderPassMaterial(*material))
        {
            return false;
        }

        m_renderPassItems.push_back(RenderPassItem{
            .materialHandle = material->getHandle(),
            .material = material,
            .graphicsPipelineHandle = resolveGraphicsPipelineHandle(material),
            .meshHandle = entity.meshRef.handle,
            .mesh = mesh,
            .firstVertex = 0u,
            .vertexCount = meshDescriptor.vertexInfo.vertexCount,
            .firstIndex = entity.firstIndex,
            .indexCount = litl::min(entity.indexCount, meshDescriptor.indexInfo.indexCount - entity.firstIndex),
            .instanceCount = 0u,
            .instanceOffset = instanceOffset
            });

        // Only update current handles on successful object retrievals and subsequent DrawListItem creation.
        return true;
    }

    bool RenderPass::isValidRenderPassMaterial(Material const& material) const noexcept
    {
        return true;
    }

    GraphicsPipelineHandle RenderPass::resolveGraphicsPipelineHandle(Material* material) const noexcept
    {
        return material->getGraphicsPipelineHandle(MaterialVariantType::Color, m_pRenderManager->getSceneRenderFormats(), true);
    }

    SetViewportAndScissorCommand RenderPass::createSetViewportAndScissorCommand(RenderView const& renderView, bool applyCameraViewport) const noexcept
    {
        vec2 viewportOffset{ vec2::zero() };
        vec2 viewportExtents{ vec2::one() };

        if (applyCameraViewport)
        {
            viewportOffset = renderView.view.viewport.offset;
            viewportExtents = renderView.view.viewport.extents;
        }

        const SetViewportAndScissorCommand setViewportScissorCommand{
            .setViewport = SetViewportCommand {
                .region = {
                    .offset = viewportOffset,
                    .extents = viewportExtents
                },
                .minDepth = 0.0f,
                .maxDepth = 1.0f
            },
            .setScissor = SetScissorCommand {
                .region = {
                    .offset = viewportOffset,
                    .extents = viewportExtents
                }
            }
        };

        return setViewportScissorCommand;
    }

    void RenderPass::resolveSourceTextures(RenderView const& renderView, Texture** colorSource, Texture** depthSource) const noexcept
    {
        *colorSource = nullptr;
        *depthSource = nullptr;

        if (renderView.renderTexture == nullptr)
        {
            return;
        }

        *colorSource = m_pObjectPool->getTexture(renderView.renderTexture->getColorTextureHandle());
        *depthSource = m_pObjectPool->getTexture(renderView.renderTexture->getDepthTextureHandle());
    }

    void RenderPass::gatherSourceTexturesIntoScratch(RenderPassContext const& context) noexcept
    {
        m_renderViewSourcesScratch.clear();

        for (const RenderView& renderView : context.renderViews)
        {
            Texture* colorSource{ nullptr };
            Texture* depthSource{ nullptr };

            resolveSourceTextures(renderView, &colorSource, &depthSource);
            m_renderViewSourcesScratch.emplace_back(colorSource, depthSource);
        }
    }

    RenderPass::RenderTargetSetup RenderPass::resolveRenderTarget(RenderView const& renderView, RenderTargetOptions const& options) const noexcept
    {
        RenderTargetSetup setup{};

        LITL_ASSERT_MSG(options.colorTargets.size() <= constants::MaxColorAttachments, "Too many color targets for one pass.", setup);
        LITL_ASSERT_MSG(!options.depthReadOnly || (options.depthLoadOp == LoadOperationType::Load), "A read-only depth attachment must be loaded.", setup);

        auto addTracked = [&setup](TextureResourceHandle handle, PassResourceAccess access, LoadOperationType loadOp)
        {
            setup.trackedUses[setup.trackedUseCount++] = PassResourceUse{
                .texture = handle,
                .access = access,
                .discard = (loadOp == LoadOperationType::Clear) || (loadOp == LoadOperationType::DontCare)
            };
        };

        auto addUntracked = [&setup](PipelineBarrierCommand const& preset, TextureResourceHandle handle, uint32_t layer)
        {
            setup.untrackedBarriers[setup.untrackedBarrierCount++] = PipelineBarrierCommand::copyWithTexture(preset, handle, layer, 1u);
        };

        BeginRenderCommand& command = setup.beginRenderCmd;
        command.layer = renderView.depthTargetOverrideLayer;
        command.colorAttachmentType = RenderAttachmentType::None;
        command.colorAttachmentCount = 0u;
        command.depthAttachmentType = RenderAttachmentType::None;

        // ---------------------------------------------------------------------------------
        // Color
        // ---------------------------------------------------------------------------------

        if (options.hasColorAttachment && renderView.view.colorEnabled)
        {
            auto addColorAttachment = [&command, &options](TextureResourceHandle handle, color clearColor)
            {
                command.colorAttachments[command.colorAttachmentCount++] = ColorAttachmentDescriptor{
                    .colorTexture = handle,
                    .loadOp = options.colorLoadOp,
                    .storeOp = options.colorStoreOp,
                    .clearColor = clearColor
                };
            };

            if (!options.colorTargets.empty())
            {
                // Camera targets
                command.colorAttachmentType = RenderAttachmentType::Supplied;

                for (const CameraTargetId id : options.colorTargets)
                {
                    const Texture* texture = (renderView.targets != nullptr) ? m_pObjectPool->getTexture(renderView.targets->get(id)) : nullptr;

                    if (texture == nullptr)
                    {
                        logWarning("Failed to resolve camera target '", getCameraTargetDescriptor(id).name, "'.");
                        return setup;
                    }

                    addColorAttachment(texture->getTextureResourceHandle(), color{ 0.0f, 0.0f, 0.0f, 0.0f });
                    addTracked(texture->getTextureResourceHandle(), PassResourceAccess::ColorAttachment, options.colorLoadOp);
                }
            }
            else if (renderView.renderTexture != nullptr)
            {
                // Scene color
                const Texture* texture = m_pObjectPool->getTexture(renderView.renderTexture->getColorTextureHandle());

                if (texture == nullptr)
                {
                    logWarning("Failed to resolve render texture color component.");
                    return setup;
                }

                command.colorAttachmentType = RenderAttachmentType::Supplied;
                addColorAttachment(texture->getTextureResourceHandle(), renderView.getExposedClearColor());
                addTracked(texture->getTextureResourceHandle(), PassResourceAccess::ColorAttachment, options.colorLoadOp);
            }
            else
            {
                command.colorAttachmentType = RenderAttachmentType::Swapchain;
                addColorAttachment({}, renderView.view.clearColor);
                addUntracked((options.colorLoadOp == LoadOperationType::Load) ? PipelineBarrierColorToColor : PipelineBarrierUndefinedToColor, {}, 0u);
            }
        }

        // ---------------------------------------------------------------------------------
        // Depth
        // ---------------------------------------------------------------------------------

        if (options.hasDepthAttachment && renderView.view.depthEnabled)
        {
            const bool isOverride = renderView.depthTargetOverrideHandle.isValid();                 // One layer of the shadow pool
            const bool isTracked = !isOverride && (renderView.renderTexture != nullptr);
            const bool isReadOnly = isTracked && options.depthReadOnly;
            TextureResourceHandle depthResourceHandle{};                                            // Left invalid for the swapchain depth

            if (isOverride || isTracked)
            {
                const Texture* texture = m_pObjectPool->getTexture(isOverride ? renderView.depthTargetOverrideHandle : renderView.renderTexture->getDepthTextureHandle());

                if (texture == nullptr)
                {
                    logWarning("Failed to resolve render texture depth component.");
                    return setup;
                }

                depthResourceHandle = texture->getTextureResourceHandle();
            }

            command.depthAttachmentType = (isOverride || isTracked) ? RenderAttachmentType::Supplied : RenderAttachmentType::Swapchain;
            command.depthAttachment = DepthAttachmentDescriptor{
                .depthTexture = depthResourceHandle,
                .loadOp = options.depthLoadOp,
                .storeOp = isReadOnly ? StoreOperationType::None : options.depthStoreOp,
                .clearDepth = 0.0f,
                .readOnly = isReadOnly
            };

            if (isTracked)
            {
                addTracked(depthResourceHandle, isReadOnly ? PassResourceAccess::DepthReadOnly : PassResourceAccess::DepthAttachment, options.depthLoadOp);
            }
            else
            {
                addUntracked((options.depthLoadOp == LoadOperationType::Load) ? PipelineBarrierDepthToDepth : PipelineBarrierUndefinedToDepthStencil, depthResourceHandle, command.layer);

                if (isOverride)
                {
                    // The previous frame may still be sampling this layer in DeferredLightingPass. Fragment shader reads are already covered, because they come before the late fragment tests.
                    setup.untrackedBarriers[setup.untrackedBarrierCount - 1u].sourceStage |= PipelineStageFlagBits::ComputeShader;
                }
            }
        }

        setup.valid = true;

        return setup;
    }

    void RenderPass::drawRenderList(CommandBufferHandle commandBufferHandle, RenderPushConstants pushConstants, DrawListOptions const& options) noexcept
    {
        GraphicsPipelineHandle boundPipelineHandle{};
        MeshHandle boundMeshHandle{};
        std::optional<uint64_t> pushedMaterialPropertiesAddr{ std::nullopt };

        for (const auto& renderPassItem : m_renderPassItems)
        {
            // --- Validate

            if (!renderPassItem.graphicsPipelineHandle.isValid() ||
                renderPassItem.vertexCount == 0u ||
                renderPassItem.indexCount == 0u ||
                renderPassItem.mesh == nullptr ||
                renderPassItem.material == nullptr)
            {
                continue;
            }

            // --- Resolve Material Properties

            uint64_t materialPropertiesAddr{ 0ull };

            if (options.requiresMaterialProperties)
            {
                if ((renderPassItem.material != nullptr) && !renderPassItem.material->ready())
                {
                    // This material has properties, but the property buffer is not yet ready. Likely a material created mid-frame. Skip rendering it for now.
                    continue;
                }

                materialPropertiesAddr = renderPassItem.material->getGraphicsBufferDeviceAddress().value_or(0ull);
            }

            // --- Resolve Mesh Buffers

            GpuBuffer* vertexBuffer = (renderPassItem.meshHandle != boundMeshHandle) ? m_pObjectPool->getGpuBuffer(renderPassItem.mesh->getVertexBuffer()) : nullptr;
            GpuBuffer* indexBuffer = (renderPassItem.meshHandle != boundMeshHandle) ? m_pObjectPool->getGpuBuffer(renderPassItem.mesh->getIndexBuffer()) : nullptr;

            if ((renderPassItem.meshHandle != boundMeshHandle) && ((vertexBuffer == nullptr) || (indexBuffer == nullptr)))
            {
                // This may be an asset that is still in the process of being loaded in.
                continue;
            }

            // --- Bind

            if (renderPassItem.graphicsPipelineHandle != boundPipelineHandle)
            {
                m_pRenderer->cmdBindGraphicsPipeline(commandBufferHandle, renderPassItem.graphicsPipelineHandle);
                boundPipelineHandle = renderPassItem.graphicsPipelineHandle;
            }

            // Push constants survive pipeline binds because every pipeline layout shares the identical fixed push constant range ({All, 0, 128}). 
            // If that ever changes, this must also re-push on pipeline change.
            if (pushedMaterialPropertiesAddr != materialPropertiesAddr)
            {
                pushConstants.materialPropertiesAddr = materialPropertiesAddr;
                m_pRenderer->cmdPushConstants(commandBufferHandle, ShaderStage::All, generic_as_byte_span(&pushConstants, sizeof(RenderPushConstants)), PipelineBindType::Graphics);
                pushedMaterialPropertiesAddr = materialPropertiesAddr;
            }

            if (renderPassItem.meshHandle != boundMeshHandle)
            {
                m_pRenderer->cmdBindVertexBuffer(commandBufferHandle, vertexBuffer->getBufferHandle(), 0ull, 0u);
                m_pRenderer->cmdBindIndexBuffer(commandBufferHandle, indexBuffer->getBufferHandle(), IndexType::Uint32);        // todo support other index sizes
                boundMeshHandle = renderPassItem.meshHandle;
            }

            // --- Instances Draw

            m_pRenderer->cmdDrawIndexed(commandBufferHandle, renderPassItem.indexCount, renderPassItem.instanceCount, renderPassItem.firstIndex, 0, renderPassItem.instanceOffset);
        }
    }

    bool RenderPass::barrierAndBeginRender(RenderPassContext const& context, RenderView const& renderView, RenderTargetOptions const& renderTargetOptions) noexcept
    {
        LITL_ASSERT_MSG(context.resourceStateTracker != nullptr, "RenderPass requires a ResourceStateTracker in the RenderPassContext", false);

        const auto renderTarget = resolveRenderTarget(renderView, renderTargetOptions);

        if (!renderTarget.valid)
        {
            return false;
        }

        m_barrierScratch.assign(renderTarget.untrackedBarriers.begin(), renderTarget.untrackedBarriers.begin() + renderTarget.untrackedBarrierCount);
        context.resourceStateTracker->require(PipelineBindType::Graphics, { renderTarget.trackedUses.data(), renderTarget.trackedUseCount }, m_barrierScratch);

        if (!m_barrierScratch.empty())
        {
            m_pRenderer->cmdPipelineBarriers(context.commandBufferHandle, m_barrierScratch);
        }

        return m_pRenderer->cmdBeginRender(context.commandBufferHandle, renderTarget.beginRenderCmd);
    }
}