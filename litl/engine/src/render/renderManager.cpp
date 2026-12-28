#include <array>
#include <chrono>
#include <format>
#include <memory>
#include <ranges>
#include <span>
#include <vector>

#include "litl-core/assert.hpp"
#include "litl-core/containers/common.hpp"
#include "litl-core/logging/logging.hpp"
#include "litl-engine/engine.hpp"
#include "litl-engine/render/cameraTargetRegistry.hpp"
#include "litl-engine/render/renderManager.hpp"
#include "litl-engine/render/renderStructs.hpp"
#include "litl-engine/render/resourceStateTracker.hpp"
#include "litl-engine/render/renderPassContext.hpp"
#include "litl-engine/render/renderView.hpp"
#include "litl-engine/render/passes/passType.hpp"
#include "litl-engine/render/passes/blitPass.hpp"
#include "litl-engine/render/passes/deferredLightingPass.hpp"
#include "litl-engine/render/passes/depthOnlyPass.hpp"
#include "litl-engine/render/passes/forwardOpaquePass.hpp"
#include "litl-engine/render/passes/forwardTransparentPass.hpp"
#include "litl-engine/render/passes/gbufferPass.hpp"
#include "litl-engine/render/passes/shadowPass.hpp"
#include "litl-engine/render/passes/computeTestPass.hpp"
#include "litl-engine/lights/lightManager.hpp"
#include "litl-engine/lights/shadows/shadowManager.hpp"
#include "litl-engine/engineCallbacks.hpp"
#include "litl-engine/objects/objectPool.hpp"
#include "litl-engine/objects/gpuBuffer.hpp"
#include "litl-engine/objects/texture.hpp"
#include "litl-engine/scene/sceneView.hpp"
#include "litl-core/services/serviceProvider.hpp"
#include "litl-engine/ecs/systems/cullingSystem.hpp"
#include "litl-platform/window/window.hpp"

#ifdef LITL_RENDERER_VULKAN
#include "litl-renderer-vulkan/integration.hpp"
#endif

#ifdef LITL_RENDERER_D3D12
#include "litl-renderer-d3d12/integration.hpp"
#endif

#ifdef LITL_RENDERER_METAL
#include "litl-renderer-metal/integration.hpp"
#endif

namespace litl
{
    namespace
    {
        static constexpr uint32_t MaxRenderWaitTimeMs = 1000u;

        struct PreparedSubView
        {
            std::span<RenderableEntity const> entities;
            uint32_t instanceBase{ 0u };
        };

        struct PreparedView
        {
            RenderViewType type{ RenderViewType::Camera };
            Camera* camera{ nullptr };
            PreparedSubView opaque{};
            PreparedSubView transparent{};
            uint32_t viewIndex{ 0u };
            uint32_t sourceIndex{ 0u };             // If a shadow view, then this is the ShadowManager index
            uint32_t priority{ 0u };
        };

        /// <summary>
        /// The rendering features a camera has enabled, which decide which intermediate targets it owns.
        /// Nothing produces or consumes camera targets yet, so this is empty for now. It will read the deferred path (M1)
        /// and the camera's PostProcessSettings (M2 onward).
        /// </summary>
        [[nodiscard]] CameraFeatureFlag getCameraFeatures([[maybe_unused]] Camera const& camera) noexcept
        {
            return camera.getFeatures();
        }

        /// <summary>
        /// Averages the GPU timestamp scopes over an interval and logs them as one line.
        /// </summary>
        class GpuTimingLog
        {
        public:

            void setup(float intervalSeconds) noexcept
            {
                m_intervalSeconds = intervalSeconds;
            }

            /// <summary>
            /// Adds a frame's timings (if they are new) and logs once the interval has elapsed.
            /// </summary>
            void update(GpuTimings const& timings, float dt) noexcept
            {
                if (m_intervalSeconds <= 0.0f)
                {
                    return;
                }

                if (!timings.scopes.empty() && (timings.frameCount != m_lastFrameCount))
                {
                    m_lastFrameCount = timings.frameCount;
                    m_sampleFrames += 1u;

                    for (const auto& scope : timings.scopes)
                    {
                        accumulate(scope);
                    }
                }

                m_elapsedSeconds += dt;

                if ((m_elapsedSeconds >= m_intervalSeconds) && (m_sampleFrames > 0u))
                {
                    log();
                    m_entries.clear();
                    m_sampleFrames = 0u;
                    m_elapsedSeconds = 0.0f;
                }
            }

        private:

            struct Entry
            {
                std::string_view name{};
                uint32_t depth{ 0u };
                double totalMilliseconds{ 0.0 };
                uint32_t samples{ 0u };
            };

            void accumulate(GpuScopeTiming const& scope) noexcept
            {
                for (auto& entry : m_entries)
                {
                    if ((entry.name == scope.name) && (entry.depth == scope.depth))
                    {
                        entry.totalMilliseconds += scope.milliseconds;
                        entry.samples += 1u;
                        return;
                    }
                }

                m_entries.push_back(Entry{ .name = scope.name, .depth = scope.depth, .totalMilliseconds = scope.milliseconds, .samples = 1u });
            }

            void log() const noexcept
            {
                std::string line = std::format("GPU ms (average of {} frames):", m_sampleFrames);

                for (const auto& entry : m_entries)
                {
                    // A scope that did not run every frame is averaged over the frames it ran in.
                    line += std::format(" {}{} {:.3f}", (entry.depth > 0u) ? "| " : "", entry.name, entry.totalMilliseconds / static_cast<double>(entry.samples));
                }

                logInfo(line);
            }

            std::vector<Entry> m_entries;
            float m_intervalSeconds{ 0.0f };
            float m_elapsedSeconds{ 0.0f };
            uint32_t m_sampleFrames{ 0u };
            uint32_t m_lastFrameCount{ ~0u };
        };
    }

    struct RenderManager::Impl
    {
        struct FrameData
        {
            RenderPerFrameData data{};
            GpuBufferHandle handle{};
        };

        struct PassData
        {
            RenderPerPassData data{};
            GpuBufferHandle handle{};
        };

        struct InstanceData
        {
            std::vector<RenderInstanceData> data;
            GpuBufferHandle handle{};
        };

        struct EntityWorldMatrices
        {
            // data for this is stored in SceneTransforms
            GpuBufferHandle handle{};
        };

        std::chrono::steady_clock::time_point startTime;
        std::shared_ptr<ObjectPool> objectPool{ nullptr };
        std::shared_ptr<LightManager> lightManager{ nullptr };
        std::shared_ptr<ShadowManager> shadowManager{ nullptr };
        std::shared_ptr<SceneView> sceneView{ nullptr };
        std::queue<GpuBufferHandle> dirtyBuffers;
        std::queue<TextureHandle> dirtyTextures;
        std::vector<PreparedView> framePreparedViews;
        std::vector<RenderView> frameRenderViews;
        std::vector<RenderPerPassData> passDataScratch;
        std::vector<RenderInstanceData> instanceDataScratch;
        std::array<TextureHandle, static_cast<uint32_t>(TextureTableReservedIndices::ReservedIndicesCount)> defaultTextures;

        Renderer* renderer{ nullptr };
        std::array<std::unique_ptr<PassBase>, static_cast<uint32_t>(PassType::Count)> passes;
        FrameData frameData{};
        PassData passData{};
        InstanceData instanceData{};
        EntityWorldMatrices worldMatrices{};
        RenderPushConstants pushConstants{};
        RenderAttachmentFormats sceneAttachmentFormats{};
        ResourceStateTracker resourceStateTracker{};
        CameraTargetRegistry cameraTargets{};
        GpuTimingLog gpuTimingLog{};
        float sceneExposure{ 1.0f };
        DebugView debugView{ DebugView::None };

        void setup(RenderManager* self, ServiceProvider& services) noexcept
        {
            startTime = std::chrono::steady_clock::now();
            objectPool = services.get<ObjectPool>();
            sceneView = services.get<SceneView>();
            lightManager = services.get<LightManager>();
            shadowManager = services.get<ShadowManager>();

            auto config = services.get<Configuration>();
            auto window = services.get<Window>();
            auto engineCallbacks = services.get<EngineCallbacks>();

            LITL_FATAL_ASSERT_MSG((objectPool != nullptr), "Failed to inject ObjectPool into RenderManager.");
            LITL_FATAL_ASSERT_MSG((lightManager != nullptr), "Failed to inject LightManager into RenderManager.");
            LITL_FATAL_ASSERT_MSG((shadowManager != nullptr), "Failed to inject ShadowManager into RenderManager.");
            LITL_FATAL_ASSERT_MSG((sceneView != nullptr), "Failed to inject SceneView into RenderManager.");
            LITL_FATAL_ASSERT_MSG((config != nullptr), "Failed to inject Configuration into RenderManager.");
            LITL_FATAL_ASSERT_MSG((window != nullptr), "Failed to inject Window into RenderManager.");
            LITL_FATAL_ASSERT_MSG((engineCallbacks != nullptr), "Failed to inject EngineCallbacks into RenderManager.");

            createRenderer(window.get(), config.get()->renderer);

            LITL_FATAL_ASSERT_MSG((renderer != nullptr), "Failed to create Renderer.");

            frameData.handle = objectPool->createGpuBuffer(GpuBufferDescriptor{
                .objectInfo = ObjectDescriptor { .name = "LITL_INTERNAL_Buffer_PerFrameData" },
                .type = BufferTypeFlagBits::BufferDeviceAddress,
                .memoryUsage = BufferMemoryUsage::PersistentMap,
                .bufferStrategy = GpuBufferingStrategy::Frame,
                .bytes = sizeof(RenderPerFrameData),
                .itemBytes = sizeof(RenderPerFrameData)
            });

            passData.handle = objectPool->createGpuBuffer(GpuBufferDescriptor{
                .objectInfo = ObjectDescriptor { .name = "LITL_INTERNAL_Buffer_PerPassData" },
                .type = BufferTypeFlagBits::BufferDeviceAddress,
                .memoryUsage = BufferMemoryUsage::PersistentMap,
                .bufferStrategy = GpuBufferingStrategy::Frame,
                .bytes = sizeof(RenderPerPassData),
                .itemBytes = sizeof(RenderPerPassData),
                .canResize = true
            });

            instanceData.handle = objectPool->createGpuBuffer(GpuBufferDescriptor{
                .objectInfo = ObjectDescriptor {.name = "LITL_INTERNAL_Buffer_InstanceData" },
                .type = BufferTypeFlagBits::BufferDeviceAddress,
                .memoryUsage = BufferMemoryUsage::PersistentMap,
                .bufferStrategy = GpuBufferingStrategy::Frame,
                .bytes = sizeof(RenderInstanceData) * 1024u,
                .itemBytes = sizeof(RenderInstanceData),
                .canResize = true
            });

            worldMatrices.handle = objectPool->createGpuBuffer(GpuBufferDescriptor{
                .objectInfo = ObjectDescriptor { .name = "LITL_INTERNAL_Buffer_WorldMatrices" },
                .type = BufferTypeFlagBits::BufferDeviceAddress,
                .memoryUsage = BufferMemoryUsage::PersistentMap,
                .bufferStrategy = GpuBufferingStrategy::Frame,
                .bytes = sizeof(mat4) * 1024u,
                .itemBytes = sizeof(mat4),
                .canResize = true
            });

            LITL_FATAL_ASSERT_MSG(frameData.handle.isValid(), "Failed to create Frame Data buffer.");
            LITL_FATAL_ASSERT_MSG(passData.handle.isValid(), "Failed to create Pass Data buffer.");
            LITL_FATAL_ASSERT_MSG(instanceData.handle.isValid(), "Failed to create Instance Data buffer.");
            LITL_FATAL_ASSERT_MSG(worldMatrices.handle.isValid(), "Failed to create World Matrices buffer.");

            createRenderPasses(self, services);
            createDefaultTextures();
            cameraTargets.setup(*objectPool, resourceStateTracker);

            engineCallbacks->getWindowCallbacks()->registerWindowResizedCallback([this](ServiceProvider& services, Window const& window)
                {
                    return this->onWindowResized(services, window);
                });

            sceneAttachmentFormats = RenderAttachmentFormats::single(
                DataFormat::RGBA16_SFloat,            // For HDR. Swapchain is BGRA8_SRGB.
                renderer->getSwapchainDepthFormat());

            setToneMap(config->engine.postProcess.toneMapper);
            setToneMapExposure(exposureFromEV100(config->engine.postProcess.ev100));
            debugView = config->engine.postProcess.debugView;

            gpuTimingLog.setup(config->engine.gpuTimingLogIntervalSeconds);
        }

        void destroy() noexcept
        {
            // Normally empty by now: destroying the ObjectPool destroys every camera, which releases its targets.
            cameraTargets.destroy();

            for (auto& pass : passes)
            {
                pass->destroy();
            }

            if (renderer != nullptr)
            {
                renderer->destroy();
                renderer = nullptr;
            }
        }

        void createRenderer(Window* window, RendererConfiguration const& rendererDescriptor) noexcept
        {
            switch (rendererDescriptor.rendererType)
            {
#ifdef LITL_RENDERER_VULKAN
            case RendererBackendType::Vulkan:
                renderer = createVulkanRenderer(window, rendererDescriptor);
                break;
#endif

#ifdef LITL_RENDERER_D3D12
            case RendererBackendType::D3D12:
                renderer = createD3D12Renderer(window, rendererDescriptor);
                break;
#endif

#ifdef LITL_RENDERER_METAL
            case RendererBackendType::Metal:
                renderer = createMetalRenderer(window, rendererDescriptor);
                break;
#endif

            default:
                break;
            }

            if (renderer == nullptr)
            {
                logError("Failed to create Renderer of type '", getRendererName(rendererDescriptor.rendererType), "'");
                return;
            }

            if (!renderer->build())
            {
                logError("Failed to build Renderer of type '", getRendererName(rendererDescriptor.rendererType), "'");
                return;
            }
        }

        void createRenderPasses(RenderManager* self, ServiceProvider& services) noexcept
        {
            passes[static_cast<uint32_t>(PassType::Shadow)] = std::make_unique<ShadowPass>();
            passes[static_cast<uint32_t>(PassType::DepthOnly)] = std::make_unique<DepthOnlyPass>();
            passes[static_cast<uint32_t>(PassType::GBuffer)] = std::make_unique<GBufferPass>();
            passes[static_cast<uint32_t>(PassType::DeferredLighting)] = std::make_unique<DeferredLightingPass>();
            passes[static_cast<uint32_t>(PassType::ForwardOpaque)] = std::make_unique<ForwardOpaquePass>();
            passes[static_cast<uint32_t>(PassType::ForwardTransparent)] = std::make_unique<ForwardTransparentPass>();
            passes[static_cast<uint32_t>(PassType::Blit)] = std::make_unique<BlitPass>();

            // ... temporary ...
            passes[static_cast<uint32_t>(PassType::TestCompute)] = std::make_unique<ComputeTestPass>();

            for (auto& pass : passes)
            {
                pass->setup(services, *self, *objectPool);
            }
        }

        [[nodiscard]] PassBase& getPass(PassType type) const noexcept
        {
            const auto index = static_cast<uint32_t>(type);

            LITL_FATAL_ASSERT(passes.size() > index);
            LITL_FATAL_ASSERT(passes[index] != nullptr);

            return *passes[index].get();
        }

        /// <summary>
        /// Runs one pass inside a GPU timestamp scope named after it.
        /// </summary>
        void processPass(PassType type, RenderPassContext const& context) noexcept
        {
            renderer->cmdBeginGpuScope(context.commandBufferHandle, getPassName(type));
            getPass(type).process(context);
            renderer->cmdEndGpuScope(context.commandBufferHandle);
        }

        void createDefaultTexture(std::string_view name, color value, uint32_t textureSlot) noexcept
        {
            const TextureDescriptor textureDesc{
                .objectInfo = ObjectDescriptor { .name = std::string(name) },
                .textureInfo = TextureResourceDescriptor {
                    .width = 1u,
                    .height = 1u,
                    .format = DataFormat::RGBA8_UNorm,
                    .residesInTextureTable = true,
                    .textureTableIndexOverride = textureSlot
                },
                .persistOnCpu = false
            };

            const TextureHandle textureHandle = objectPool->createTexture(textureDesc);
            Texture* texture = objectPool->getTexture(textureHandle);

            if (texture != nullptr)
            {
                const std::array<uint8_t, 4> pixels = { 
                    static_cast<uint8_t>((value.r() * 255.0f) + 0.5f), 
                    static_cast<uint8_t>((value.g() * 255.0f) + 0.5f), 
                    static_cast<uint8_t>((value.b() * 255.0f) + 0.5f), 
                    static_cast<uint8_t>((value.a() * 255.0f) + 0.5f) };

                if (texture->setPixelBytes(as_byte_span(pixels)))
                {
                    if (!texture->apply(std::nullopt))
                    {
                        logError("Failed to apply pixel bytes for default texture '", name, "'");
                    }
                }
                else
                {
                    logError("Failed to set pixel bytes for default texture '", name, "'");
                }
            }

            defaultTextures[textureSlot] = textureHandle;
        }

        void createDefaultTextures() noexcept
        {
            createDefaultTexture("LITL_INTERNAL_Texture_Pink", colors::Pink, static_cast<uint32_t>(TextureTableReservedIndices::Pink));
            createDefaultTexture("LITL_INTERNAL_Texture_White", colors::White, static_cast<uint32_t>(TextureTableReservedIndices::White));
            createDefaultTexture("LITL_INTERNAL_Texture_Black", colors::Black, static_cast<uint32_t>(TextureTableReservedIndices::Black));
            createDefaultTexture("LITL_INTERNAL_Texture_Normal", color{ 0.5f, 0.5f, 1.0f, 1.0f }, static_cast<uint32_t>(TextureTableReservedIndices::Normal));
        }

        void trackDirtyBuffer(GpuBufferHandle handle) noexcept
        {
            dirtyBuffers.push(handle);
        }

        void trackDirtyTexture(TextureHandle handle) noexcept
        {
            dirtyTextures.push(handle);
        }

        /// <summary>
        /// Invoked once per frame to render the scene.
        /// </summary>
        void onRender(float dt) noexcept
        {
            processDeferredDataTransfers();     // is this where this should live? ... todo ...

            auto& cullingBucket = CullingSystem::getCombinedCullingBucket();

            if (!renderer->beginRender(MaxRenderWaitTimeMs))
            {
                logWarning("Failed to secure renderer before timing out after ", MaxRenderWaitTimeMs, " ms");
                return;
            }

            const auto frameData = renderer->getFrameData();
            auto frameCommandBuffer = renderer->cmdBeginFrame();

            // Timings from framesInFlight frames ago, read back by beginRender.
            gpuTimingLog.update(renderer->getGpuTimings(), dt);

            renderer->cmdBeginGpuScope(frameCommandBuffer, "Frame");

            sortVisibleEntities(cullingBucket);
            updatePerFrameData(frameCommandBuffer, dt);
            updateLightData();
            updateWorldMatrices(frameCommandBuffer);
            gatherPreparedViews(cullingBucket, framePreparedViews);
            writeViewData(frameCommandBuffer, framePreparedViews, frameRenderViews);
            acquireCameraTargets(frameRenderViews, frameData.frameCount);

            if (!frameRenderViews.empty() && goodToGo())
            {
                const RenderPassContext renderPassContext{
                    .commandBufferHandle = frameCommandBuffer,
                    .pushConstants = pushConstants,
                    .resourceStateTracker = &resourceStateTracker,
                    .renderViews = frameRenderViews
                };

                processPass(PassType::Shadow, renderPassContext);
                processPass(PassType::DepthOnly, renderPassContext);
                processPass(PassType::GBuffer, renderPassContext);
                processPass(PassType::DeferredLighting, renderPassContext);
                processPass(PassType::ForwardOpaque, renderPassContext);
                processPass(PassType::ForwardTransparent, renderPassContext);
                //processPass(PassType::TestCompute, renderPassContext);
                processPass(PassType::Blit, renderPassContext);
            }
            else
            {
                // No active views. Just perform a screen clear.
                renderer->cmdPipelineBarrier(frameCommandBuffer, PipelineBarrierUndefinedToColor);
                
                if (renderer->cmdBeginRender(frameCommandBuffer, BeginRenderCommand{ .colorAttachments = { ColorAttachmentDescriptor { .loadOp = LoadOperationType::Clear } } }))
                {
                    renderer->cmdEndRender(frameCommandBuffer);
                }
            }

            renderer->cmdPipelineBarrier(frameCommandBuffer, PipelineBarrierColorToPresent);
            renderer->cmdEndGpuScope(frameCommandBuffer);      // Frame
            renderer->cmdEnd(frameCommandBuffer);
            renderer->submitCommands(frameCommandBuffer);
            renderer->endRender();
        }

        /// <summary>
        /// Performs all deferred buffer data transfers from CPU to GPU.
        /// </summary>
        void processDeferredDataTransfers() noexcept
        {
            if (dirtyBuffers.empty() && dirtyTextures.empty())
            {
                return;
            }

            // todo: update this to use jobs in the future. doing single-threaded for the moment just to get it working.
            auto scopedCommandBuffer = renderer->createScopedCommandBuffer();

            {
                auto scopedBufferUpload = renderer->cmdBeginBufferUpload(scopedCommandBuffer.get());

                while (!dirtyBuffers.empty())
                {
                    auto gpuBufferHandle = dirtyBuffers.front(); dirtyBuffers.pop();
                    auto* gpuBuffer = objectPool->getGpuBuffer(gpuBufferHandle);

                    if (gpuBuffer != nullptr)
                    {
                        gpuBuffer->flushData({}, scopedCommandBuffer.get());
                    }
                }

                while (!dirtyTextures.empty())
                {
                    auto textureHandle = dirtyTextures.front(); dirtyTextures.pop();
                    auto* texture = objectPool->getTexture(textureHandle);

                    if (texture != nullptr)
                    {
                        texture->flushData({}, scopedCommandBuffer.get());
                    }
                }
            }
        }

        /// <summary>
        /// Sorts entities by material, mesh, etc. to build up their render order.
        /// </summary>
        /// <param name="cullingBucket"></param>
        void sortVisibleEntities(CullingBucket& cullingBucket) noexcept
        {
            // Do a single-thread sequential sort of all camera entities for now.
            // Profile in the future under stress tests and determine if we need to split work into jobs.

            for (size_t vidx = 0u; vidx < CullingSystem::getCullViews().size(); vidx++)
            {
                auto& cullBucketView = cullingBucket.views[vidx];

                if (cullBucketView.opaque.empty() && cullBucketView.transparent.empty())
                {
                    continue;
                }

                std::sort(cullBucketView.opaque.begin(), cullBucketView.opaque.end(), [](RenderableEntity const& a, RenderableEntity const& b) -> bool {
                    // Simple sort by material and then mesh for now. This sort will group all entities of the same material and mesh together. Example result:
                    //     [(mat0, mesh0), (mat0, mesh0), (mat0, mesh3), (mat1, mesh2), (mat1, mesh2), (mat1, mesh4), (mat2, mesh5)]

                    if (a.materialRef.handle.index != b.materialRef.handle.index)
                    {
                        return (a.materialRef.handle.index < b.materialRef.handle.index);
                    }

                    return (a.meshRef.handle.index < b.meshRef.handle.index);
                });

                std::sort(cullBucketView.transparent.begin(), cullBucketView.transparent.end(), [](RenderableEntity const& a, RenderableEntity const& b) -> bool {
                    // Transparent entities are sorted by distance to camera, descending (back-to-front)
                    return (a.distanceSquared > b.distanceSquared);
                });
            }
        }

        /// <summary>
        /// Updates the FrameData buffer which is supplied by default to all shaders via the push constants.
        /// </summary>
        void updatePerFrameData(CommandBufferHandle commandBuffer, float dt) noexcept
        {
            auto data = renderer->getFrameData();

            frameData.data.frame = data.frameCount;
            frameData.data.frameIndex = data.frameInFlightIndex;
            frameData.data.deltaTime = dt;
            frameData.data.elapsedTime = std::chrono::duration<float>(std::chrono::steady_clock::now() - startTime).count();

            auto* frameGpuBuffer = objectPool->getGpuBuffer(frameData.handle);
            LITL_ASSERT_MSG((frameGpuBuffer != nullptr), "Attempting to render without a valid PerFrameData buffer.", );

            frameGpuBuffer->swapBuffers(data.frameInFlightIndex);
            frameGpuBuffer->setDataImmediate(as_byte_span(frameData.data), commandBuffer);
            pushConstants.perFrameDataAddr = frameGpuBuffer->getBufferDeviceAddress().value();
        }

        /// <summary>
        /// Updates the pushed light data buffer address.
        /// </summary>
        void updateLightData() noexcept
        {
            const auto* lightGpuBuffer = lightManager->getLightDataBuffer();
            LITL_ASSERT_MSG((lightGpuBuffer != nullptr), "Attempting to render without a valid light data buffer.", );
            pushConstants.lightDataAddr = lightGpuBuffer->getBufferDeviceAddress().value();
        }

        /// <summary>
        /// Updates the world matrix SSBO whose source is the active SceneTransforms.
        /// </summary>
        void updateWorldMatrices(CommandBufferHandle commandBuffer) noexcept
        {
            auto currWorldMatrices = sceneView->getWorldMatrices();
            auto* worldMatrixBuffer = objectPool->getGpuBuffer(worldMatrices.handle);
            LITL_ASSERT_MSG((worldMatrixBuffer != nullptr), "Attempting to render without a valid WorldMatrices buffer.", );

            worldMatrixBuffer->swapBuffers(frameData.data.frameIndex);

            if (worldMatrixBuffer->getItemCapacity() < currWorldMatrices.size())
            {
                if (!worldMatrixBuffer->resizeItems(currWorldMatrices.size(), 2u, false, true))
                {
                    logError("Failed to resize internal WorldMatrix GPU Buffer.");
                    return;
                }
            }

            worldMatrixBuffer->setDataImmediate(generic_as_byte_span(currWorldMatrices.data(), currWorldMatrices.size_bytes()), commandBuffer);
            pushConstants.worldMatricesAddr = worldMatrixBuffer->getBufferDeviceAddress().value();
        }

        /// <summary>
        /// Are all buffer addresses valid?
        /// </summary>
        bool goodToGo() noexcept
        {
            LITL_ASSERT_MSG(pushConstants.perFrameDataAddr != 0ull, "Attempting to render with an invalid PerFrameData address.", false);
            LITL_ASSERT_MSG(pushConstants.worldMatricesAddr != 0ull, "Attempting to render with an invalid WorldMatrices address.", false);

            return true;
        }

        /// <summary>
        /// CPU block until the GPU is done.
        /// </summary>
        void halt() noexcept
        {
            if (renderer == nullptr)
            {
                return;
            }

            renderer->halt();
        }

        WindowCallbackResult onWindowResized(ServiceProvider& services, Window const& window) noexcept
        {
            if (window.isMinimized())
            {
                return WindowCallbackResult::Continue;
            }

            // The callback is invoked at a CPU sync point, but need to ensure the GPU is not working on any affected render textures.
            halt();

            // Update ALL render textures whose size is tied to the swapchain.
            std::vector<RenderTextureHandle> allRenderTextureHandles;
            objectPool->getAllRenderTextureHandles(allRenderTextureHandles);

            for (const auto& rtHandle : allRenderTextureHandles)
            {
                RenderTexture* rt = objectPool->getRenderTexture(rtHandle);

                if ((rt != nullptr) && (rt->getSizePolicy() == RenderTextureSizePolicy::SwapchainRelative))
                {
                    if (!rt->resize({}, window.getFrameBufferWidth(), window.getFrameBufferHeight()))
                    {
                        logWarning("RenderManager failed to resize render texture '", rt->getDescriptor().objectInfo.name, "' following window resize.");
                    }
                }
            }

            return WindowCallbackResult::Continue;
        }

        /// <summary>
        /// Decides which views exist this frame and assigned viewIndex and instanceBase with a running total.
        /// </summary>
        void gatherPreparedViews(CullingBucket const& cullingBucket, std::vector<PreparedView>& preparedViews) noexcept
        {
            preparedViews.clear();

            uint32_t viewIndex{ 0u };
            uint32_t instanceBase{ 0u };
            uint32_t transparentInstanceBase{ 0u };

            for (size_t vidx = 0ull; vidx < CullingSystem::getCullViews().size(); ++vidx)
            {
                const auto& cullView = CullingSystem::getCullViews()[vidx];
                const auto& cullBucketView = cullingBucket.views[vidx];

                if ((cullView.type != CullViewType::Shadow) && (cullBucketView.opaque.empty() && cullBucketView.transparent.empty()))
                {
                    // Skip cameras with no renderables. Do not skip shadows with no renderables or else their layers will never be cleared.
                    continue;
                }

                PreparedView preparedView{
                    .type = (cullView.type == CullViewType::Shadow ? RenderViewType::Shadow : RenderViewType::Camera),
                    .camera = cullView.camera,
                    .opaque = PreparedSubView {.entities = cullBucketView.opaque},
                    .transparent = PreparedSubView{.entities = cullBucketView.transparent},
                    .viewIndex = viewIndex,
                    .sourceIndex = cullView.sourceIndex,
                    .priority = (cullView.camera != nullptr ? cullView.camera->getCameraPriority() : 0u)
                };

                if ((preparedView.type == RenderViewType::Camera) && (preparedView.camera != nullptr) && (preparedView.camera->getColorEnabled() == false))
                {
                    preparedView.type = RenderViewType::DepthOnly;
                }

                preparedView.opaque.instanceBase = instanceBase;                                        // This matches the logic in writeViewData where all opaque entity instance data is added and then all transparent entity instance data is added.
                instanceBase += static_cast<uint32_t>(cullBucketView.opaque.size());
                preparedView.transparent.instanceBase = instanceBase;
                instanceBase += static_cast<uint32_t>(cullBucketView.transparent.size());

                preparedViews.push_back(preparedView);
                viewIndex += 1u;
            }
        }

        /// <summary>
        /// Gives every camera view the intermediate targets its features need, sized to its render texture, and releases
        /// targets of cameras that have stopped rendering. Targets are sized to the render texture, not the camera viewport:
        /// passes render into the whole render texture and the viewport is only applied when compositing to the swapchain.
        /// </summary>
        void acquireCameraTargets(std::vector<RenderView>& renderViews, uint32_t frame) noexcept
        {
            auto& deferredLighting = static_cast<DeferredLightingPass&>(getPass(PassType::DeferredLighting));

            for (auto& renderView : renderViews)
            {
                // DepthOnly cameras skip the post stack entirely, and shadow views have no camera.
                if ((renderView.type != RenderViewType::Camera) || (renderView.renderTexture == nullptr))
                {
                    continue;
                }

                const Camera* camera = objectPool->getCamera(renderView.camera);

                if (camera == nullptr)
                {
                    continue;
                }

                renderView.targets = cameraTargets.acquire(
                    renderView.camera,
                    renderView.renderTexture->getWidth(),
                    renderView.renderTexture->getHeight(),
                    getCameraFeatures(*camera),
                    frame);

                renderView.shadingPath = deferredLighting.supportsView(renderView) ? ShadingPath::Deferred : ShadingPath::Forward;
                renderView.debugView = (renderView.shadingPath == ShadingPath::Deferred) ? debugView : DebugView::None;
            }

            cameraTargets.releaseUnused(frame);
        }

        /// <summary>
        /// Gathers the RenderPerPassData and RenderInstanceData for each view and uploads it to the GPU.
        /// RenderViews are returned out which point to the appropriate location into each buffer for each view.
        /// Note that the ordering of the output RenderViews is draw order (based on camera priority if present).
        /// </summary>
        void writeViewData(CommandBufferHandle commandBufferHandle, std::span<PreparedView const> preparedViews, std::vector<RenderView>& renderViews) noexcept
        {
            renderViews.clear();

            if (preparedViews.empty())
            {
                return;
            }

            // -----------------------------------------------------------------------------
            // CPU-side RenderPerPassData and RenderInstanceData arrays

            passDataScratch.clear();
            instanceDataScratch.clear();

            for (const auto& preparedView : preparedViews)
            {
                LITL_ASSERT_MSG(preparedView.viewIndex == passDataScratch.size(), "Mismatch between preparedView.viewIndex and passData.size", );
                LITL_ASSERT_MSG(preparedView.opaque.instanceBase == instanceDataScratch.size(), "Mismatch between preparedView.opaque.instanceBase and instanceDataScratch.size", );

                RenderPerPassData perPassData;
                bool perPassDataError = false;

                if ((preparedView.type == RenderViewType::Camera) || (preparedView.type == RenderViewType::DepthOnly))
                {
                    if (preparedView.camera != nullptr)
                    {
                        perPassData.viewMatrix = preparedView.camera->getViewMatrix();
                        perPassData.projMatrix = preparedView.camera->getProjectionMatrix();
                        perPassData.viewProjMatrix = preparedView.camera->getViewProjectionMatrix();
                        perPassData.cameraPosition = vec4(preparedView.camera->getWorldPosition());
                        perPassData.shadowDataAddr = shadowManager->getCameraShadowDataAddress(preparedView.sourceIndex);
                        perPassData.exposure = resolveExposure(*preparedView.camera);

                        const vec2 viewportSize = resolveViewportSize(*preparedView.camera);
                        perPassData.viewportSize = viewportSize;
                        perPassData.invViewportSize = vec2(1.0f / viewportSize.x(), 1.0f / viewportSize.y());
                    }
                    else
                    {
                        logError("Null camera provided while building prepared views.");
                        perPassDataError = true;
                    }
                }
                else if (preparedView.type == RenderViewType::Shadow)
                {
                    const auto* shadowView = shadowManager->getShadowView(preparedView.sourceIndex);

                    if (shadowView != nullptr)
                    {
                        perPassData.viewMatrix = shadowView->viewMatrix;
                        perPassData.projMatrix = shadowView->projMatrix;
                        perPassData.viewProjMatrix = shadowView->viewProjMatrix;
                        perPassData.cameraPosition = vec4(shadowView->eyePosition);
                    }
                    else
                    {
                        logError("Failed to retrieve ShadowView at index ", preparedView.sourceIndex, " while building prepared views.");
                        perPassDataError = true;
                    }
                }
                else
                {
                    logError("PreparedView with unhandled type of ", static_cast<uint32_t>(preparedView.type), " found while building RenderPerPassData.");
                    perPassDataError = true;
                }

                if (!perPassDataError)
                {
                    // Inverted from the exact matrices the GPU rasterizes with, so that reconstructing a position from depth is a true round trip.
                    perPassData.invViewMatrix = perPassData.viewMatrix.inverted();
                    perPassData.invProjMatrix = perPassData.projMatrix.inverted();
                    perPassData.invViewProjMatrix = perPassData.viewProjMatrix.inverted();

                    passDataScratch.push_back(perPassData);
                }
                else
                {
                    passDataScratch.emplace_back();         // Maintain indexing
                }

                for (const auto& opaqueEntity : preparedView.opaque.entities)
                {
                    instanceDataScratch.push_back(RenderInstanceData{
                        .gpuIndex = sceneView->getGpuBufferIndex(opaqueEntity.entity),
                        .materialSlot = resolveMaterialSlot(opaqueEntity)
                    });
                }

                for (const auto& transparentEntity : preparedView.transparent.entities)
                {
                    instanceDataScratch.push_back(RenderInstanceData{
                        .gpuIndex = sceneView->getGpuBufferIndex(transparentEntity.entity),
                        .materialSlot = resolveMaterialSlot(transparentEntity)
                    });
                }
            }

            // -----------------------------------------------------------------------------
            // Upload buffers

            const uint64_t passDataAddr = uploadFrameBuffer(commandBufferHandle, passData.handle, generic_as_byte_span(passDataScratch.data(), passDataScratch.size() * sizeof(RenderPerPassData)), passDataScratch.size());
            const uint64_t instanceDataAddr = uploadFrameBuffer(commandBufferHandle, instanceData.handle, generic_as_byte_span(instanceDataScratch.data(), instanceDataScratch.size() * sizeof(RenderInstanceData)), instanceDataScratch.size());

            if ((passDataAddr == 0ull) || (instanceDataAddr == 0ull))
            {
                // Leave renderViews empty. Caller falls back to the swapchain clear.
                return;
            }

            // -----------------------------------------------------------------------------
            // Hand out the per-view buffer addresses

            renderViews.reserve(preparedViews.size());

            for (const auto& preparedView : preparedViews)
            {
                RenderView renderView{
                    .renderTexture = (preparedView.camera != nullptr) ? objectPool->getRenderTexture(preparedView.camera->getRenderTextureHandle()) : nullptr,
                    .sortedOpaqueEntities = preparedView.opaque.entities,
                    .sortedTransparentEntities = preparedView.transparent.entities,
                    .perPassDataAddr = passDataAddr + (preparedView.viewIndex * sizeof(RenderPerPassData)),
                    .opaqueInstanceDataAddr = instanceDataAddr + (preparedView.opaque.instanceBase * sizeof(RenderInstanceData)),
                    .transparentInstanceDataAddr = instanceDataAddr + (preparedView.transparent.instanceBase * sizeof(RenderInstanceData)),
                    .type = preparedView.type,
                    .priority = preparedView.priority,
                    .camera = (preparedView.camera != nullptr) ? preparedView.camera->getHandle() : CameraHandle{}
                };

                if ((preparedView.type == RenderViewType::Camera) || (preparedView.type == RenderViewType::DepthOnly))
                {
                    if (preparedView.camera != nullptr)
                    {
                        renderView.view = ResolvedView::fromCamera(*preparedView.camera);
                        renderView.exposure = resolveExposure(*preparedView.camera);
                    }
                    else
                    {
                        logError("PreparedView with type of Camera or DepthOnly has null .camera");
                        continue;
                    }
                }
                else if (preparedView.type == RenderViewType::Shadow)
                {
                    // .view
                    const auto* shadowView = shadowManager->getShadowView(preparedView.sourceIndex);

                    if (shadowView != nullptr)
                    {
                        renderView.view = ResolvedView::fromShadowView(*shadowView);
                        renderView.shadowBias = shadowView->bias;
                    }
                    else
                    {
                        logError("Failed to retrieve ShadowView at index ", preparedView.sourceIndex, " while building render views.");
                        continue;
                    }

                    // .renderTargetOverrideHandle and .renderTargetOverrideLayer
                    switch (shadowView->type)
                    {
                    case ShadowCasterType::Directional:
                        renderView.depthTargetOverrideHandle = shadowManager->getDirectionalShadowTexture();
                        renderView.depthTargetOverrideLayer = shadowView->layer;
                        break;

                    case ShadowCasterType::Spot:
                    case ShadowCasterType::Point:
                    default:
                        logError("Unhandled ShadowCasterType of ", static_cast<uint32_t>(shadowView->type), " encountered while building render views.");
                        continue;
                    }
                }
                else
                {
                    logError("PreparedView with unhandled type of ", static_cast<uint32_t>(preparedView.type), " while building ResolvedViews.");
                    continue;
                }

                renderViews.push_back(renderView);
            }

            // Sort from lower priority to high
            std::ranges::stable_sort(renderViews, std::less{}, [](RenderView const& v) { return v.priority; });
        }

        /// <summary>
        /// Looks up the material slot index for the specified entity.
        /// If the entity does not have a valid index then a slot of 0 is returned. We still want to create a record, even if it is ultimately skipped.
        /// </summary>
        [[nodiscard]] uint32_t resolveMaterialSlot(RenderableEntity const& renderableEntity) noexcept
        {
            const Material* material = objectPool->getMaterial(renderableEntity.materialRef.handle);

            if (material != nullptr)
            {
                const uint32_t materialIndex = material->getSlotIndex(renderableEntity.materialRef.slot);

                if (materialIndex != constants::uint32_null_index)
                {
                    return materialIndex;
                }
            }

            return 0u;
        }

        /// <summary>
        /// Returns the GPU buffer's device address after successful data upload. Returns 0 on failure.
        /// </summary>
        [[nodiscard]] uint64_t uploadFrameBuffer(CommandBufferHandle commandBufferHandle, GpuBufferHandle gpuBufferHandle, std::span<std::byte const> bytes, size_t itemCount) noexcept
        {
            GpuBuffer* gpuBuffer = objectPool->getGpuBuffer(gpuBufferHandle);

            if (gpuBuffer == nullptr)
            {
                return 0ull;
            }

            gpuBuffer->swapBuffers(frameData.data.frameIndex);

            if (gpuBuffer->getItemCapacity() < itemCount)
            {
                if (!gpuBuffer->resizeItems(itemCount, 2u, false, true))
                {
                    logError("Failed to resize GPU Buffer '", gpuBuffer->getDescriptor().objectInfo.name, "' for an item count of ", itemCount);
                    return 0ull;
                }
            }

            gpuBuffer->setDataImmediate(bytes, commandBufferHandle);

            return gpuBuffer->getBufferDeviceAddress().value_or(0ull);
        }

        void setToneMap(ToneMapper tonemap) noexcept
        {
            static_cast<BlitPass*>(&getPass(PassType::Blit))->setToneMapper(tonemap);
        }

        void setToneMapExposure(float exposure) noexcept
        {
            sceneExposure = max(exposure, 0.0f);
        }

        /// <summary>
        /// The exposure that the camera's scene color is written with.
        /// A camera without a render texture writes straight to the swapchain, which is never tone mapped, so it is not exposed either.
        /// </summary>
        [[nodiscard]] float resolveExposure(Camera const& camera) const noexcept
        {
            return (objectPool->getRenderTexture(camera.getRenderTextureHandle()) != nullptr) ? sceneExposure : 1.0f;
        }

        /// <summary>
        /// The size in pixels of what the camera renders into. Never zero.
        /// </summary>
        [[nodiscard]] vec2 resolveViewportSize(Camera const& camera) const noexcept
        {
            const RenderTexture* renderTexture = objectPool->getRenderTexture(camera.getRenderTextureHandle());
            const auto swapchain = renderer->getSwapchainDimensions();

            const uint32_t width = (renderTexture != nullptr) ? renderTexture->getWidth() : swapchain.width;
            const uint32_t height = (renderTexture != nullptr) ? renderTexture->getHeight() : swapchain.height;

            return vec2(static_cast<float>(max(width, 1u)), static_cast<float>(max(height, 1u)));
        }
    };

    RenderManager::RenderManager()
        : m_pImpl(std::make_unique<RenderManager::Impl>())
    {

    }

    RenderManager::~RenderManager()
    {
        // ... Required since the ServiceProvider stores this in a std::shared_ptr ...
    }

    void RenderManager::setup(Authority<Engine> authority, ServiceProvider& services) noexcept
    {
        m_pImpl->setup(this, services);
    }

    void RenderManager::destroy(Authority<Engine> authority) noexcept
    {
        m_pImpl->destroy();
    }

    Renderer const* RenderManager::getRenderer() const noexcept
    {
        return m_pImpl->renderer;
    }

    void RenderManager::trackDirtyBuffer(Authority<GpuBuffer> auth, GpuBufferHandle handle) noexcept
    {
        m_pImpl->trackDirtyBuffer(handle);
    }

    void RenderManager::trackDirtyTexture(Authority<Texture> auth, TextureHandle handle) noexcept
    {
        m_pImpl->trackDirtyTexture(handle);
    }

    void RenderManager::halt() noexcept
    {
        m_pImpl->halt();
    }

    void RenderManager::onRender(Authority<EngineCallbacks> authority, float dt) noexcept
    {
        m_pImpl->onRender(dt);
    }

    RenderAttachmentFormats RenderManager::getSceneRenderFormats() const noexcept
    {
        return m_pImpl->sceneAttachmentFormats;
    }

    RenderAttachmentFormats RenderManager::getSwapchainRenderFormats() const noexcept
    {
        if (m_pImpl->renderer == nullptr)
        {
            return RenderAttachmentFormats{};
        }
        else
        {
            return RenderAttachmentFormats::single(
                m_pImpl->renderer->getSwapchainImageFormat(),
                m_pImpl->renderer->getSwapchainDepthFormat());
        }
    }

    TextureHandle RenderManager::getDefaultTextureHandle(TextureTableReservedIndices textureIndex) const noexcept
    {
        const uint32_t index = static_cast<uint32_t>(textureIndex);

        if (index >= static_cast<uint32_t>(TextureTableReservedIndices::ReservedIndicesCount))
        {
            return TextureHandle{};
        }

        return m_pImpl->defaultTextures[index];
    }

    void RenderManager::setToneMap(ToneMapper tonemap) noexcept
    {
        m_pImpl->setToneMap(tonemap);
    }

    void RenderManager::setToneMapExposure(float exposure) noexcept
    {
        m_pImpl->setToneMapExposure(exposure);
    }

    ToneMapper RenderManager::getToneMapper() const noexcept
    {
        return static_cast<BlitPass*>(&m_pImpl->getPass(PassType::Blit))->getToneMapper();
    }

    float RenderManager::getToneMapExposure() const noexcept
    {
        return m_pImpl->sceneExposure;
    }

    void RenderManager::setDebugView(DebugView view) noexcept
    {
        m_pImpl->debugView = (view < DebugView::Count) ? view : DebugView::None;
    }

    DebugView RenderManager::getDebugView() const noexcept
    {
        return m_pImpl->debugView;
    }

    void RenderManager::releaseCameraTargets(Authority<ObjectPool> auth, CameraHandle camera) noexcept
    {
        m_pImpl->cameraTargets.release(camera);
    }

    void RenderManager::trackResourceState(Authority<RenderTexture> auth, TextureResourceHandle handle, uint32_t mipCount) noexcept
    {
        m_pImpl->resourceStateTracker.track(handle, mipCount);
    }

    void RenderManager::untrackResourceState(Authority<RenderTexture> auth, TextureResourceHandle handle) noexcept
    {
        m_pImpl->resourceStateTracker.untrack(handle);
    }

    void RenderManager::invalidateCameraHistory(CameraHandle camera) noexcept
    {
        m_pImpl->cameraTargets.invalidateHistory(camera);
    }

    uint64_t RenderManager::getCameraTargetResidentBytes() const noexcept
    {
        return m_pImpl->cameraTargets.residentBytes();
    }
}