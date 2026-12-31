#include <cstddef>

#include "litl-core/math/common.hpp"
#include "litl-core/services/serviceProvider.hpp"
#include "litl-engine/assets/assetManager.hpp"
#include "litl-engine/objects/objectPool.hpp"
#include "litl-engine/render/cameraTargets.hpp"
#include "litl-engine/render/renderManager.hpp"
#include "litl-engine/render/renderPassContext.hpp"
#include "litl-engine/render/resourceStateTracker.hpp"
#include "litl-engine/render/passes/compositePass.hpp"
#include "litl-renderer/renderer.hpp"
#include "litl-renderer/utility.hpp"

namespace litl
{
    namespace
    {
        struct CompositePushConstants
        {
            enum class Mode : uint32_t
            {
                Color = 0u,
                DepthFinite = 1u,
                DepthInfinite = 2u,
                DepthOrthographic = 3u
            };

            uint32_t sourceTextureIndex{ 0u };
            uint32_t mode{ static_cast<uint32_t>(Mode::Color) };
            float zNear{ 0.0f };
            float zFar{ 0.0f };
            uint32_t tonemapper{ static_cast<uint32_t>(ToneMapper::None) };
            uint32_t convertSRGB{ 0u };
            float vignetteIntensity{ 0.0f };
            float vignetteSmoothness{ 0.0f };
            vec2 vignetteScale{};
            uint32_t bloomTextureIndex{ 0u };
            float bloomIntensity{ 0.0f };           // 0 = off, bloomTextureIndex is not used

            [[nodiscard]] static CompositePushConstants create(RenderView const& renderView, Texture* color, Texture* depth, Texture const* bloom, bool convertSRGB, vec2 outputSize) noexcept
            {
                CompositePushConstants pushConstants{};

                if (color != nullptr)
                {
                    pushConstants.sourceTextureIndex = packTextureSlotSamplerIndex(color->getTextureTableIndex(), static_cast<uint32_t>(SamplerPredefines::LinearClampNoMip));
                    pushConstants.mode = static_cast<uint32_t>(Mode::Color);
                }
                else if (depth != nullptr)
                {
                    pushConstants.sourceTextureIndex = packTextureSlotSamplerIndex(depth->getTextureTableIndex(), static_cast<uint32_t>(SamplerPredefines::LinearClampNoMip));

                    // Only a perspective projection writes the view depth to w.
                    const bool isPerspective = (renderView.view.projMat.get(2u, 3u) != 0.0f);
                    pushConstants.mode = static_cast<uint32_t>(isPerspective ? Mode::DepthFinite : Mode::DepthOrthographic);
                }

                if ((renderView.type == RenderViewType::Camera) || (renderView.type == RenderViewType::DepthOnly))
                {
                    pushConstants.zNear = max(renderView.view.near, constants::epsilon);
                    pushConstants.zFar = renderView.view.far;
                }

                pushConstants.convertSRGB = convertSRGB;

                if (renderView.debugView == DebugView::None)        // Debug views show plain values
                {
                    // The aspect ratio of what is seen on screen, which is not that of the render texture if the camera has its own viewport.
                    const vec2 screenSize{ outputSize.x() * renderView.view.viewport.extents.x(), outputSize.y() * renderView.view.viewport.extents.y() };

                    pushConstants.tonemapper = static_cast<uint32_t>(renderView.toneMapper);
                    pushConstants.vignetteIntensity = renderView.vignette.intensity;
                    pushConstants.vignetteSmoothness = renderView.vignette.smoothness;
                    pushConstants.vignetteScale = getVignetteScale(renderView.vignette.roundness, screenSize.x() / screenSize.y());
                }

                if ((color != nullptr) && (bloom != nullptr))
                {
                    pushConstants.bloomTextureIndex = packTextureSlotSamplerIndex(bloom->getTextureTableIndex(), static_cast<uint32_t>(SamplerPredefines::LinearClampNoMip));
                    pushConstants.bloomIntensity = renderView.bloom.intensity;
                }

                return pushConstants;
            }
        };

        static_assert(offsetof(CompositePushConstants, vignetteScale) == 32u);
        static_assert(offsetof(CompositePushConstants, bloomTextureIndex) == 40u);
        static_assert(sizeof(CompositePushConstants) == 48u);

        /// <summary>
        /// The texture that BloomPass wrote for the view this frame, or null if there is none.
        /// </summary>
        [[nodiscard]] Texture const* getBloomTexture(RenderView const& renderView, ObjectPool& objectPool) noexcept
        {
            return (renderView.hasBloom && (renderView.targets != nullptr)) ? objectPool.getTexture(renderView.targets->get(CameraTargetId::BloomChain)) : nullptr;
        }
    }

    void CompositePass::setup(ServiceProvider& services, RenderManager& renderManager, ObjectPool& objectPool) noexcept
    {
        RenderPass::setup(services, renderManager, objectPool);
        m_pAssetManager = services.get<AssetManager>().get();
        m_shaderAssetHandle = m_pAssetManager->getShaderHandle("litl/shaders/composite");

        if (!m_shaderAssetHandle.isValid())
        {
            logError("CompositePass could not find the shader asset 'litl/shaders/composite'. Nothing will be drawn to the window. Is the LITL assets directory copied next to the executable?");
        }
    }

    void CompositePass::process(RenderPassContext const& context) noexcept
    {
        // ---------------------------------------------------------------------------------
        // Barrier on the textures that are read for each view

        gatherSourceTexturesIntoScratch(context);

        m_barrierScratch.clear();

        for (const auto& renderViewSource : m_renderViewSourcesScratch)
        {
            const Texture* source = (renderViewSource.color != nullptr) ? renderViewSource.color : renderViewSource.depth;

            if (source != nullptr)
            {
                const PassResourceUse use{ .texture = source->getTextureResourceHandle(), .access = PassResourceAccess::Sampled };
                context.resourceStateTracker->require(PipelineBindType::Graphics, { &use, 1u }, m_barrierScratch);
            }
        }

        for (const auto& renderView : context.renderViews)
        {
            const Texture* bloom = getBloomTexture(renderView, *m_pObjectPool);

            if (bloom != nullptr)
            {
                // Only the first mip is sampled, but the view in the texture table covers all of them.
                const PassResourceUse use{ .texture = bloom->getTextureResourceHandle(), .access = PassResourceAccess::Sampled, .mipCount = ResourceStateTracker::AllRemainingMips };
                context.resourceStateTracker->require(PipelineBindType::Graphics, { &use, 1u }, m_barrierScratch);
            }
        }

        if (!m_barrierScratch.empty())
        {
            m_pRenderer->cmdPipelineBarriers(context.commandBufferHandle, m_barrierScratch);
        }

        for (uint32_t i = 0u; i < static_cast<uint32_t>(RenderOutput::Count); ++i)
        {
            const auto output = static_cast<RenderOutput>(i);

            if (m_pRenderManager->isOutputVisible(output))
            {
                processOutput(context, output);
            }
        }
    }

    void CompositePass::processOutput(RenderPassContext const& context, RenderOutput output) noexcept
    {
        // Barrier on the output and then draw the source RT of each of its views onto it. Also clears it if there are none.

        if (beginOutputRender(context, output))
        {
            if (ensurePipelineExists())
            {
                const auto outputDimensions = m_pRenderManager->getOutputSize(output);
                const vec2 outputSize{ static_cast<float>(outputDimensions.width), static_cast<float>(outputDimensions.height) };
                const bool convertSRGB = !dataFormatIsSRGB(getOutputFormat());       // Otherwise writing to it already converts

                for (uint32_t i = 0u; i < static_cast<uint32_t>(context.renderViews.size()); ++i)
                {
                    const RenderView& renderView = context.renderViews[i];
                    const RenderViewSources& renderViewSources = m_renderViewSourcesScratch[i];

                    if ((renderView.output != output) || ((renderViewSources.color == nullptr) && (renderViewSources.depth == nullptr)))
                    {
                        continue;
                    }

                    const CompositePushConstants pushConstants = CompositePushConstants::create(
                        renderView,
                        renderViewSources.color,
                        renderViewSources.depth,
                        getBloomTexture(renderView, *m_pObjectPool),
                        convertSRGB,
                        outputSize);

                    m_pRenderer->cmdSetViewportAndScissor(context.commandBufferHandle, createSetViewportAndScissorCommand(renderView, true));
                    m_pRenderer->cmdBindGraphicsPipeline(context.commandBufferHandle, m_graphicsPipelineHandle);
                    m_pRenderer->cmdPushConstants(context.commandBufferHandle, ShaderStage::All, generic_as_byte_span(&pushConstants, sizeof(CompositePushConstants)), PipelineBindType::Graphics);
                    m_pRenderer->cmdDraw(context.commandBufferHandle, 3u, 1u, 0u, 0u);
                }
            }

            m_pRenderer->cmdEndRender(context.commandBufferHandle);
        }
    }

    DataFormat CompositePass::getOutputFormat() const noexcept
    {
        // The same for all outputs: either all of them are textures, or there only is the swapchain.
        const RenderTexture* outputTexture = m_pObjectPool->getRenderTexture(m_pRenderManager->getOutputTextureHandle(RenderOutput::Game));

        return (outputTexture != nullptr) ? outputTexture->getDescriptor().colorFormat : m_pRenderer->getSwapchainImageFormat();
    }

    bool CompositePass::beginOutputRender(RenderPassContext const& context, RenderOutput output) noexcept
    {
        constexpr RenderTargetOptions renderTargetOptions{
            .colorLoadOp = LoadOperationType::Clear,
            .colorStoreOp = StoreOperationType::Store,
            .hasColorAttachment = true,
            .hasDepthAttachment = false
        };

        const RenderView outputRenderView{
            .view = ResolvedView {
                .colorEnabled = true,
                .depthEnabled = false
            },
            .renderTexture = m_pObjectPool->getRenderTexture(m_pRenderManager->getOutputTextureHandle(output))        // Null for the swapchain
        };

        return barrierAndBeginRender(context, outputRenderView, renderTargetOptions);
    }

    bool CompositePass::ensurePipelineExists() noexcept
    {
        // We create our own graphics pipeline from a single shader module to avoid limitations of proper Materials.
        // For example, Materials always provide a vertex input layout which we do not use for a full-screen triangle.

        if (m_graphicsPipelineHandle.isValid())
        {
            return true;
        }

        auto* shaderAsset = (m_pAssetManager != nullptr) ? m_pAssetManager->getShader(m_shaderAssetHandle) : nullptr;

        if ((shaderAsset == nullptr) || (shaderAsset->shader == nullptr))
        {
            return false;           // Complete asset failure.
        }

        const auto shaderModuleHandle = shaderAsset->shader->getShaderModuleHandle();

        if (!shaderModuleHandle.isValid())
        {
            return false;           // Still loading ...
        }

        const GraphicsPipelineDescriptor graphicsPipelineDescriptor{
            .vertex = PipelineShaderDescriptor {
                .handle = shaderModuleHandle,
                .stage = ShaderStage::Vertex,
                .entryPoint = "vertexMain"
            },
            .fragment = PipelineShaderDescriptor {
                .handle = shaderModuleHandle,
                .stage = ShaderStage::Fragment,
                .entryPoint = "fragmentMain"
            },
            .renderTargets = RenderTargetFormats{
                .colorAttachments = { getOutputFormat() },
                .colorAttachmentCount = 1u
            },                                          // no depth targets when drawing to the swapchain
            .vertexInput = {},                          // no vertex bindings or attributes for a full-screen triangle
            .rasterization = RasterizationState{
                .cullMode = CullMode::None 
            },
            .depthStencil = DepthStencilState{
                .depthState = DepthState{
                    .depthTestEnabled = false, 
                    .depthWriteEnabled = false 
                }
            },
            .colorBlend = ColorBlendState{
                .colorAttachmentBlendStates = { ColorBlendAttachmentState{} }
            }
        };

        m_graphicsPipelineHandle = m_pRenderer->createGraphicsPipeline(graphicsPipelineDescriptor);

        return m_graphicsPipelineHandle.isValid();
    }
}