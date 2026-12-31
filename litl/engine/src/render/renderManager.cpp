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
#include "litl-engine/render/taa.hpp"
#include "litl-engine/render/passes/passType.hpp"
#include "litl-engine/render/passes/bloomPass.hpp"
#include "litl-engine/render/passes/compositePass.hpp"
#include "litl-engine/render/passes/deferredLightingPass.hpp"
#include "litl-engine/render/passes/depthOnlyPass.hpp"
#include "litl-engine/render/passes/forwardOpaquePass.hpp"
#include "litl-engine/render/passes/forwardTransparentPass.hpp"
#include "litl-engine/render/passes/gbufferPass.hpp"
#include "litl-engine/render/passes/shadowPass.hpp"
#include "litl-engine/render/passes/lightClusterPass.hpp"
#include "litl-engine/render/passes/ssaoPass.hpp"
#include "litl-engine/render/passes/taaPass.hpp"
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
#include "litl-renderer/gpuTimingAverager.hpp"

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
            uint32_t renderViewIndex{ constants::uint32_null_index };      // Set by createRenderViews. Null if the view can not be rendered.
        };

        /// <summary>
        /// Averages the GPU timestamp scopes over an interval and logs them as one line.
        /// </summary>
        class GpuTimingLog
        {
        public:

            void setup(float intervalSeconds) noexcept
            {
                m_isEnabled = (intervalSeconds > 0.0f);
                m_averager = GpuTimingAverager{ intervalSeconds };
            }

            /// <summary>
            /// Adds a frame's timings (if they are new) and logs once the interval has elapsed.
            /// </summary>
            void update(GpuTimings const& timings, float dt) noexcept
            {
                if (m_isEnabled && m_averager.update(timings, dt))
                {
                    log();
                }
            }

        private:

            void log() const noexcept
            {
                std::string line = std::format("GPU ms (average of {} frames):", m_averager.getFrameCount());

                for (const auto& scope : m_averager.getAverages())
                {
                    line += std::format(" {}{} {:.3f}", (scope.depth > 0u) ? "| " : "", scope.name, scope.averageMilliseconds);
                }

                logInfo(line);
            }

            GpuTimingAverager m_averager{ 0.0f };
            bool m_isEnabled{ false };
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
            GpuBufferHandle previousHandle{};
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
        PassBase* overlayPass{ nullptr };               // Not owned. See RenderManager::setOverlayPass

        struct Output
        {
            RenderTextureHandle texture{};              // Invalid if it is drawn into the window. See RenderManager::setOutputSize
            bool isVisible{ true };
        };

        std::array<Output, static_cast<size_t>(RenderOutput::Count)> outputs{};
        bool hasRendered{ false };
        FrameData frameData{};
        PassData passData{};
        InstanceData instanceData{};
        EntityWorldMatrices worldMatrices{};
        RenderPushConstants pushConstants{};
        RenderAttachmentFormats sceneAttachmentFormats{};
        ResourceStateTracker resourceStateTracker{};
        std::vector<PipelineBarrierCommand> sceneBarrierScratch;
        CameraTargetRegistry cameraTargets{};
        GpuTimingLog gpuTimingLog{};
        PostProcessSettings defaultPostProcess{};       // For cameras without their own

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

            worldMatrices.previousHandle = objectPool->createGpuBuffer(GpuBufferDescriptor{
                .objectInfo = ObjectDescriptor { .name = "LITL_INTERNAL_Buffer_PreviousWorldMatrices" },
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
            LITL_FATAL_ASSERT_MSG(worldMatrices.previousHandle.isValid(), "Failed to create Previous World Matrices buffer.");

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

            defaultPostProcess = config->engine.postProcess;

            gpuTimingLog.setup(config->engine.gpuTimingLogIntervalSeconds);

            if (overlayPass != nullptr)
            {
                overlayPass->setup(services, *self, *objectPool);
            }
        }

        void destroy() noexcept
        {
            // Normally empty by now: destroying the ObjectPool destroys every camera, which releases its targets.
            cameraTargets.destroy();

            if ((overlayPass != nullptr) && (renderer != nullptr))      // Only set up if there is a renderer
            {
                overlayPass->destroy();
            }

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
            passes[static_cast<uint32_t>(PassType::LightClusters)] = std::make_unique<LightClusterPass>();
            passes[static_cast<uint32_t>(PassType::GBuffer)] = std::make_unique<GBufferPass>();
            passes[static_cast<uint32_t>(PassType::Ssao)] = std::make_unique<SsaoPass>();
            passes[static_cast<uint32_t>(PassType::DeferredLighting)] = std::make_unique<DeferredLightingPass>();
            passes[static_cast<uint32_t>(PassType::ForwardOpaque)] = std::make_unique<ForwardOpaquePass>();
            passes[static_cast<uint32_t>(PassType::ForwardTransparent)] = std::make_unique<ForwardTransparentPass>();
            passes[static_cast<uint32_t>(PassType::Taa)] = std::make_unique<TaaPass>();
            passes[static_cast<uint32_t>(PassType::Bloom)] = std::make_unique<BloomPass>();
            passes[static_cast<uint32_t>(PassType::Composite)] = std::make_unique<CompositePass>();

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

        [[nodiscard]] Output& getOutput(RenderOutput output) noexcept
        {
            return outputs[static_cast<size_t>(output)];
        }

        [[nodiscard]] Output const& getOutput(RenderOutput output) const noexcept
        {
            return outputs[static_cast<size_t>(output)];
        }

        /// <summary>
        /// Is the window left to the overlay pass?
        /// </summary>
        [[nodiscard]] bool usesOutputTextures() const noexcept
        {
            return getOutput(RenderOutput::Game).texture.isValid();
        }

        [[nodiscard]] bool isOutputVisible(RenderOutput output) const noexcept
        {
            const bool isTexture = getOutput(output).texture.isValid();

            return isTexture ? getOutput(output).isVisible : (output == RenderOutput::Game);
        }

        [[nodiscard]] SwapChainDimensions getOutputSize(RenderOutput output) const noexcept
        {
            const RenderTexture* texture = objectPool->getRenderTexture(getOutput(output).texture);

            return (texture != nullptr) ? SwapChainDimensions{ .width = texture->getWidth(), .height = texture->getHeight() } : renderer->getSwapchainDimensions();
        }

        void setOutputSize(RenderOutput output, uint32_t width, uint32_t height) noexcept
        {
            RenderTextureHandle& outputTexture = getOutput(output).texture;

            width = clamp(width, 1u, RenderTexture::MaxDimensions);
            height = clamp(height, 1u, RenderTexture::MaxDimensions);

            if (!outputTexture.isValid())
            {
                LITL_ASSERT_MSG(!hasRendered, "The first call to setOutputSize has to be before the first frame.", );
                LITL_ASSERT_MSG(((output == RenderOutput::Game) || usesOutputTextures()), "The Game output has to be given a size first.", );

                outputTexture = objectPool->createRenderTexture(RenderTextureDescriptor{
                    .objectInfo = ObjectDescriptor{ .name = (output == RenderOutput::Game) ? "LITL_INTERNAL_RenderTexture_Game" : "LITL_INTERNAL_RenderTexture_Editor" },
                    .sizePolicy = RenderTextureSizePolicy::Fixed,
                    .fixedWidth = width,
                    .fixedHeight = height,
                    .colorFormat = DataFormat::RGBA8_UNorm
                });

                if (!outputTexture.isValid())
                {
                    logError("Failed to create the texture of a render output.");
                }

                return;
            }

            const SwapChainDimensions current = getOutputSize(output);

            if ((width == current.width) && (height == current.height))
            {
                return;
            }

            halt();         // The previous frame may still use the textures that are replaced

            if (!objectPool->getRenderTexture(outputTexture)->resize(width, height))
            {
                logWarning("Failed to resize the texture of a render output to ", width, "x", height, ".");
                return;
            }

            resizeRelativeTextures(output, width, height);
        }

        void resizeRelativeTextures(RenderOutput output, uint32_t width, uint32_t height) noexcept
        {
            std::vector<RenderTextureHandle> allRenderTextureHandles;
            objectPool->getAllRenderTextureHandles(allRenderTextureHandles);

            for (const auto& rtHandle : allRenderTextureHandles)
            {
                RenderTexture* rt = objectPool->getRenderTexture(rtHandle);

                if ((rt != nullptr) && (rt->getSizePolicy() == RenderTextureSizePolicy::SwapchainRelative) && (rt->getDescriptor().output == output))
                {
                    if (!rt->resize({}, width, height))
                    {
                        logWarning("RenderManager failed to resize render texture '", rt->getDescriptor().objectInfo.name, "' to follow the size of its output.");
                    }
                }
            }
        }

        [[nodiscard]] TextureResourceHandle getOutputTextureResource(RenderOutput output) const noexcept
        {
            const RenderTexture* renderTexture = objectPool->getRenderTexture(getOutput(output).texture);
            const Texture* texture = (renderTexture != nullptr) ? objectPool->getTexture(renderTexture->getColorTextureHandle()) : nullptr;

            return (texture != nullptr) ? texture->getTextureResourceHandle() : TextureResourceHandle{};
        }

        void requireOutputTexture(CommandBufferHandle commandBuffer, RenderOutput output, PassResourceAccess access, bool discard) noexcept
        {
            const PassResourceUse use{ .texture = getOutputTextureResource(output), .access = access, .discard = discard };

            sceneBarrierScratch.clear();
            resourceStateTracker.require(PipelineBindType::Graphics, { &use, 1u }, sceneBarrierScratch);

            if (!sceneBarrierScratch.empty())
            {
                renderer->cmdPipelineBarriers(commandBuffer, sceneBarrierScratch);
            }
        }

        void clearSwapchain(CommandBufferHandle commandBuffer) noexcept
        {
            renderer->cmdPipelineBarrier(commandBuffer, PipelineBarrierUndefinedToColor);

            if (renderer->cmdBeginRender(commandBuffer, BeginRenderCommand{ .colorAttachments = { ColorAttachmentDescriptor { .loadOp = LoadOperationType::Clear } } }))
            {
                renderer->cmdEndRender(commandBuffer);
            }
        }

        void clearOutputTexture(CommandBufferHandle commandBuffer, RenderOutput output) noexcept
        {
            requireOutputTexture(commandBuffer, output, PassResourceAccess::ColorAttachment, true);

            const BeginRenderCommand command{
                .colorAttachmentType = RenderAttachmentType::Supplied,
                .colorAttachments = { ColorAttachmentDescriptor{ .colorTexture = getOutputTextureResource(output), .loadOp = LoadOperationType::Clear } }
            };

            if (renderer->cmdBeginRender(commandBuffer, command))
            {
                renderer->cmdEndRender(commandBuffer);
            }
        }

        template<typename Function>
        void forEachVisibleOutput(Function&& function) noexcept
        {
            for (uint32_t i = 0u; i < static_cast<uint32_t>(RenderOutput::Count); ++i)
            {
                if (isOutputVisible(static_cast<RenderOutput>(i)))
                {
                    function(static_cast<RenderOutput>(i));
                }
            }
        }

        /// <summary>
        /// Runs the overlay pass, if there is one. The swapchain image must be in the color layout.
        /// </summary>
        void processOverlayPass(CommandBufferHandle commandBuffer) noexcept
        {
            if (overlayPass == nullptr)
            {
                return;
            }

            // The overlay blends with what was just drawn.
            renderer->cmdPipelineBarrier(commandBuffer, PipelineBarrierColorToColor);

            renderer->cmdBeginGpuScope(commandBuffer, "Overlay");
            overlayPass->process(RenderPassContext{
                .commandBufferHandle = commandBuffer,
                .pushConstants = pushConstants,
                .resourceStateTracker = &resourceStateTracker,
                .renderViews = frameRenderViews
            });
            renderer->cmdEndGpuScope(commandBuffer);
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

            hasRendered = true;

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
            createRenderViews(framePreparedViews, frameRenderViews);
            acquireCameraTargets(frameRenderViews, frameData.frameCount);
            static_cast<LightClusterPass&>(getPass(PassType::LightClusters)).assignClusters(frameRenderViews, lightManager->getPointLightCount());
            writeViewData(frameCommandBuffer, framePreparedViews, frameRenderViews);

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
                processPass(PassType::LightClusters, renderPassContext);
                processPass(PassType::GBuffer, renderPassContext);
                processPass(PassType::Ssao, renderPassContext);
                processPass(PassType::DeferredLighting, renderPassContext);
                processPass(PassType::ForwardOpaque, renderPassContext);
                processPass(PassType::ForwardTransparent, renderPassContext);
                processPass(PassType::Taa, renderPassContext);
                processPass(PassType::Bloom, renderPassContext);
                processPass(PassType::Composite, renderPassContext);
            }
            else
            {
                // No active views. Just perform a screen clear.
                if (usesOutputTextures())
                {
                    forEachVisibleOutput([&](RenderOutput output) { clearOutputTexture(frameCommandBuffer, output); });
                }
                else
                {
                    clearSwapchain(frameCommandBuffer);
                }
            }

            if (usesOutputTextures())
            {
                // Nothing was drawn into the window yet. The overlay pass does that, and can sample the outputs.
                forEachVisibleOutput([&](RenderOutput output) { requireOutputTexture(frameCommandBuffer, output, PassResourceAccess::Sampled, false); });
                clearSwapchain(frameCommandBuffer);
            }

            processOverlayPass(frameCommandBuffer);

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
        /// Updates the world matrix SSBOs, of this frame and the previous one, whose source is the active SceneTransforms.
        /// </summary>
        void updateWorldMatrices(CommandBufferHandle commandBuffer) noexcept
        {
            const std::span<mat4 const> current = sceneView->getWorldMatrices();
            const std::span<mat4 const> previous = sceneView->getPreviousWorldMatrices();

            pushConstants.worldMatricesAddr = uploadFrameBuffer(commandBuffer, worldMatrices.handle, generic_as_byte_span(current.data(), current.size_bytes()), current.size());
            pushConstants.prevWorldMatricesAddr = uploadFrameBuffer(commandBuffer, worldMatrices.previousHandle, generic_as_byte_span(previous.data(), previous.size_bytes()), previous.size());
        }

        /// <summary>
        /// Are all buffer addresses valid?
        /// </summary>
        bool goodToGo() noexcept
        {
            LITL_ASSERT_MSG(pushConstants.perFrameDataAddr != 0ull, "Attempting to render with an invalid PerFrameData address.", false);
            LITL_ASSERT_MSG(pushConstants.worldMatricesAddr != 0ull, "Attempting to render with an invalid WorldMatrices address.", false);
            LITL_ASSERT_MSG(pushConstants.prevWorldMatricesAddr != 0ull, "Attempting to render with an invalid PreviousWorldMatrices address.", false);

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
            // With output textures, everything follows their size and not that of the window.
            if (window.isMinimized() || usesOutputTextures())
            {
                return WindowCallbackResult::Continue;
            }

            // The callback is invoked at a CPU sync point, but need to ensure the GPU is not working on any affected render textures.
            halt();

            resizeRelativeTextures(RenderOutput::Game, window.getFrameBufferWidth(), window.getFrameBufferHeight());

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

                // Do not skip views with no renderables. Cameras still have to show their clear color, and shadow layers still have to be cleared.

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
        /// Also decides which optional passes each view gets. That has to happen before writeViewData, as the TAA jitter is part of the uploaded matrices.
        /// </summary>
        void acquireCameraTargets(std::vector<RenderView>& renderViews, uint32_t frame) noexcept
        {
            auto& deferredLighting = static_cast<DeferredLightingPass&>(getPass(PassType::DeferredLighting));
            auto& ssao = static_cast<SsaoPass&>(getPass(PassType::Ssao));
            auto& taa = static_cast<TaaPass&>(getPass(PassType::Taa));
            auto& bloom = static_cast<BloomPass&>(getPass(PassType::Bloom));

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
                    camera->getFeatures(),
                    frame);

                renderView.shadingPath = deferredLighting.supportsView(renderView) ? ShadingPath::Deferred : ShadingPath::Forward;
                renderView.debugView = (renderView.shadingPath == ShadingPath::Deferred) ? resolvePostProcess(*camera).debugView : DebugView::None;
                renderView.hasSsao = ssao.supportsView(renderView);             // Depends on shadingPath and debugView
                renderView.hasTaa = taa.supportsView(renderView);               // Depends on debugView

                if (renderView.hasTaa)
                {
                    prepareTaa(renderView, frame);
                }

                renderView.hasBloom = bloom.supportsView(renderView);           // Depends on debugView and finalColor
            }

            cameraTargets.releaseUnused(frame);
        }

        /// <summary>
        /// Sets what a view with TAA needs to jitter its matrices and to look up its history, and points the passes after TAA to its result.
        /// </summary>
        void prepareTaa(RenderView& renderView, uint32_t frame) noexcept
        {
            const CameraTargets& targets = *renderView.targets;

            renderView.taa.jitter = getTaaJitter(frame);
            renderView.taa.historyValid = targets.historyValid;

            if (targets.historyValid)
            {
                renderView.taa.reprojection = getReprojectionMatrix(renderView.view.viewProjMat, targets.historyViewProj);
                renderView.taa.previousViewProj = targets.historyViewProj;
                renderView.taa.historyExposureScale = renderView.exposure / targets.historyExposure;
            }

            renderView.finalColor = targets.getHistoryCurrent();
        }

        /// <summary>
        /// Creates a RenderView for each view that can be rendered, in the same order. Their buffer addresses are not set until writeViewData.
        /// </summary>
        void createRenderViews(std::span<PreparedView> preparedViews, std::vector<RenderView>& renderViews) noexcept
        {
            renderViews.clear();
            renderViews.reserve(preparedViews.size());

            for (auto& preparedView : preparedViews)
            {
                RenderView renderView{
                    .renderTexture = (preparedView.camera != nullptr) ? objectPool->getRenderTexture(preparedView.camera->getRenderTextureHandle()) : nullptr,
                    .sortedOpaqueEntities = preparedView.opaque.entities,
                    .sortedTransparentEntities = preparedView.transparent.entities,
                    .type = preparedView.type,
                    .priority = preparedView.priority,
                    .camera = (preparedView.camera != nullptr) ? preparedView.camera->getHandle() : CameraHandle{}
                };

                if ((preparedView.type == RenderViewType::Camera) || (preparedView.type == RenderViewType::DepthOnly))
                {
                    if (preparedView.camera != nullptr)
                    {
                        renderView.output = preparedView.camera->getOutput();
                        renderView.view = ResolvedView::fromCamera(*preparedView.camera);
                        renderView.exposure = resolveExposure(*preparedView.camera);

                        const PostProcessSettings postProcess = resolvePostProcess(*preparedView.camera);
                        renderView.toneMapper = postProcess.toneMapper;
                        renderView.vignette = postProcess.vignette;
                        renderView.ssao = postProcess.ssao;
                        renderView.bloom = postProcess.bloom;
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

                    case ShadowCasterType::Point:
                        renderView.depthTargetOverrideHandle = shadowManager->getPointShadowTexture();
                        renderView.depthTargetOverrideLayer = shadowView->layer;
                        break;

                    case ShadowCasterType::Spot:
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

                if (renderView.renderTexture != nullptr)
                {
                    renderView.finalColor = renderView.renderTexture->getColorTextureHandle();
                }

                preparedView.renderViewIndex = static_cast<uint32_t>(renderViews.size());
                renderViews.push_back(renderView);
            }
        }

        /// <summary>
        /// Gathers the RenderPerPassData and RenderInstanceData for each view, uploads it to the GPU, and points the RenderViews to it.
        /// Afterwards the RenderViews are in draw order (based on camera priority if present), so PreparedView::renderViewIndex is no longer valid.
        /// </summary>
        void writeViewData(CommandBufferHandle commandBufferHandle, std::span<PreparedView const> preparedViews, std::vector<RenderView>& renderViews) noexcept
        {
            if (renderViews.empty())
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

                if (preparedView.renderViewIndex != constants::uint32_null_index)
                {
                    const RenderView& renderView = renderViews[preparedView.renderViewIndex];

                    RenderPerPassData perPassData{};
                    perPassData.viewMatrix = renderView.view.viewMat;
                    perPassData.projMatrix = renderView.view.projMat;
                    perPassData.viewProjMatrix = renderView.view.viewProjMat;
                    perPassData.prevViewProjMatrix = (renderView.hasTaa && renderView.taa.historyValid) ? renderView.taa.previousViewProj : renderView.view.viewProjMat;
                    perPassData.cameraPosition = vec4(renderView.view.position);
                    perPassData.exposure = renderView.exposure;
                    perPassData.lightClustersAddr = renderView.lightClustersAddr;

                    if (preparedView.type != RenderViewType::Shadow)
                    {
                        perPassData.shadowDataAddr = shadowManager->getCameraShadowDataAddress(preparedView.sourceIndex);

                        const vec2 viewportSize = resolveViewportSize(*preparedView.camera);
                        perPassData.viewportSize = viewportSize;
                        perPassData.invViewportSize = vec2(1.0f / viewportSize.x(), 1.0f / viewportSize.y());

                        if (renderView.hasTaa)
                        {
                            perPassData.projMatrix = jitterProjection(renderView.view.projMat, renderView.taa.jitter, viewportSize);
                            perPassData.viewProjMatrix = perPassData.projMatrix * perPassData.viewMatrix;
                        }
                    }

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
                // Nothing can be drawn. Caller falls back to the swapchain clear.
                renderViews.clear();
                return;
            }

            // -----------------------------------------------------------------------------
            // Hand out the per-view buffer addresses

            for (const auto& preparedView : preparedViews)
            {
                if (preparedView.renderViewIndex == constants::uint32_null_index)
                {
                    continue;
                }

                RenderView& renderView = renderViews[preparedView.renderViewIndex];
                renderView.perPassDataAddr = passDataAddr + (preparedView.viewIndex * sizeof(RenderPerPassData));
                renderView.opaqueInstanceDataAddr = instanceDataAddr + (preparedView.opaque.instanceBase * sizeof(RenderInstanceData));
                renderView.transparentInstanceDataAddr = instanceDataAddr + (preparedView.transparent.instanceBase * sizeof(RenderInstanceData));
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

        [[nodiscard]] PostProcessSettings resolvePostProcess(Camera const& camera) const noexcept
        {
            return camera.getPostProcessSettings().value_or(defaultPostProcess);
        }

        /// <summary>
        /// The exposure that the camera's scene color is written with.
        /// A camera without a render texture writes straight to the swapchain, which is never tone mapped, so it is not exposed either.
        /// </summary>
        [[nodiscard]] float resolveExposure(Camera const& camera) const noexcept
        {
            return (objectPool->getRenderTexture(camera.getRenderTextureHandle()) != nullptr) ? exposureFromEV100(resolvePostProcess(camera).ev100) : 1.0f;
        }

        /// <summary>
        /// The size in pixels of what the camera renders into. Never zero.
        /// </summary>
        [[nodiscard]] vec2 resolveViewportSize(Camera const& camera) const noexcept
        {
            const RenderTexture* renderTexture = objectPool->getRenderTexture(camera.getRenderTextureHandle());
            const auto outputSize = getOutputSize(camera.getOutput());

            const uint32_t width = (renderTexture != nullptr) ? renderTexture->getWidth() : outputSize.width;
            const uint32_t height = (renderTexture != nullptr) ? renderTexture->getHeight() : outputSize.height;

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

    void RenderManager::setOverlayPass(PassBase* pass) noexcept
    {
        LITL_ASSERT_MSG((m_pImpl->renderer == nullptr), "The overlay pass has to be set before the engine is started.", );
        LITL_ASSERT_MSG(((pass == nullptr) || (m_pImpl->overlayPass == nullptr)), "There already is an overlay pass.", );

        m_pImpl->overlayPass = pass;
    }

    void RenderManager::setOutputSize(RenderOutput output, uint32_t width, uint32_t height) noexcept
    {
        m_pImpl->setOutputSize(output, width, height);
    }

    SwapChainDimensions RenderManager::getOutputSize(RenderOutput output) const noexcept
    {
        return m_pImpl->getOutputSize(output);
    }

    RenderTextureHandle RenderManager::getOutputTextureHandle(RenderOutput output) const noexcept
    {
        return m_pImpl->getOutput(output).texture;
    }

    void RenderManager::setOutputVisible(RenderOutput output, bool visible) noexcept
    {
        m_pImpl->getOutput(output).isVisible = visible;
    }

    bool RenderManager::isOutputVisible(RenderOutput output) const noexcept
    {
        return m_pImpl->isOutputVisible(output);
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

    PostProcessSettings RenderManager::getPostProcessSettings(Camera const& camera) const noexcept
    {
        return m_pImpl->resolvePostProcess(camera);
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

    void RenderManager::markCameraHistoryWritten(Authority<TaaPass> auth, CameraHandle camera, mat4 const& viewProj, float exposure) noexcept
    {
        m_pImpl->cameraTargets.markHistoryWritten(camera, viewProj, exposure);
    }

    uint64_t RenderManager::getCameraTargetResidentBytes() const noexcept
    {
        return m_pImpl->cameraTargets.residentBytes();
    }
}