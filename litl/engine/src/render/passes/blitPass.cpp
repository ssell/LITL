#include "litl-core/math/common.hpp"
#include "litl-core/services/serviceProvider.hpp"
#include "litl-engine/assets/assetManager.hpp"
#include "litl-engine/objects/objectPool.hpp"
#include "litl-engine/render/renderManager.hpp"
#include "litl-engine/render/renderPassContext.hpp"
#include "litl-engine/render/passes/blitPass.hpp"
#include "litl-renderer/renderer.hpp"
#include "litl-renderer/utility.hpp"

namespace litl
{
    namespace
    {
        struct BlitPushConstants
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
            float exposure{ 1.0f };         // Linear multiplier applied to the sampled color before passing to the tonemapper.
            uint32_t tonemapper{ static_cast<uint32_t>(ToneMapper::None) };
            uint32_t convertSRGB{ 0u };

            [[nodiscard]] static BlitPushConstants create(RenderView const& renderView, Texture* color, Texture* depth, ToneMapper tonemapper, float exposure, bool convertSRGB) noexcept
            {
                BlitPushConstants pushConstants{};

                if (color != nullptr)
                {
                    pushConstants.sourceTextureIndex = packTextureSlotSamplerIndex(color->getTextureTableIndex(), static_cast<uint32_t>(SamplerPredefines::LinearClampNoMip));
                    pushConstants.mode = static_cast<uint32_t>(Mode::Color);
                }
                else if (depth != nullptr)
                {
                    pushConstants.sourceTextureIndex = packTextureSlotSamplerIndex(depth->getTextureTableIndex(), static_cast<uint32_t>(SamplerPredefines::LinearClampNoMip));
                    pushConstants.mode = static_cast<uint32_t>(Mode::DepthInfinite);
                }

                if ((renderView.type == RenderViewType::Camera) || (renderView.type == RenderViewType::DepthOnly))
                {
                    pushConstants.zNear = max(renderView.view.near, constants::epsilon);
                    pushConstants.zFar = renderView.view.far;
                }

                pushConstants.tonemapper = static_cast<uint32_t>(tonemapper);
                pushConstants.exposure = exposure;
                pushConstants.convertSRGB = convertSRGB;

                return pushConstants;
            }
        };
    }

    void BlitPass::setup(ServiceProvider& services, RenderManager& renderManager, ObjectPool& objectPool) noexcept
    {
        RenderPass::setup(services, renderManager, objectPool);
        m_pAssetManager = services.get<AssetManager>().get();
        m_shaderAssetHandle = m_pAssetManager->getShaderHandle("litl/shaders/blit");

        if (!dataFormatIsSRGB(renderManager.getRenderer()->getSwapchainImageFormat()))
        {
            // Swapchain is not a _SRGB format, so we will need to manually convert during the blit.
            m_requireManualSRGB = true;
        }
    }

    void BlitPass::setToneMapper(ToneMapper tonemapper) noexcept
    {
        m_tonemapper = tonemapper;
    }

    void BlitPass::setToneMapExposure(float exposure) noexcept
    {
        m_tonemapExposure = max(exposure, 0.0f);
    }

    ToneMapper BlitPass::getToneMapper() const noexcept
    {
        return m_tonemapper;
    }

    float BlitPass::getToneMapExposure() const noexcept
    {
        return m_tonemapExposure;
    }

    void BlitPass::process(RenderPassContext const& context) noexcept
    {
        // ---------------------------------------------------------------------------------
        // Barrier on each view's source RT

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

        if (!m_barrierScratch.empty())
        {
            m_pRenderer->cmdPipelineBarriers(context.commandBufferHandle, m_barrierScratch);
        }

        // ---------------------------------------------------------------------------------
        // Barrier on swapchain and then blit each view's source RT onto it

        if (beginSwapchainRender(context))
        {
            if (ensurePipelineExists())
            {
                for (uint32_t i = 0u; i < static_cast<uint32_t>(context.renderViews.size()); ++i)
                {
                    const RenderView& renderView = context.renderViews[i];
                    const RenderViewSources& renderViewSources = m_renderViewSourcesScratch[i];

                    if ((renderViewSources.color == nullptr) && (renderViewSources.depth == nullptr))
                    {
                        continue;
                    }

                    const BlitPushConstants pushConstants = BlitPushConstants::create(renderView, renderViewSources.color, renderViewSources.depth, m_tonemapper, m_tonemapExposure, m_requireManualSRGB);

                    m_pRenderer->cmdSetViewportAndScissor(context.commandBufferHandle, createSetViewportAndScissorCommand(renderView, true));
                    m_pRenderer->cmdBindGraphicsPipeline(context.commandBufferHandle, m_graphicsPipelineHandle);
                    m_pRenderer->cmdPushConstants(context.commandBufferHandle, ShaderStage::All, generic_as_byte_span(&pushConstants, sizeof(BlitPushConstants)), PipelineBindType::Graphics);
                    m_pRenderer->cmdDraw(context.commandBufferHandle, 3u, 1u, 0u, 0u);
                }
            }

            m_pRenderer->cmdEndRender(context.commandBufferHandle);
        }
    }

    bool BlitPass::beginSwapchainRender(RenderPassContext const& context) noexcept
    {
        constexpr RenderTargetOptions renderTargetOptions{
            .colorLoadOp = LoadOperationType::Clear,
            .colorStoreOp = StoreOperationType::Store,
            .hasColorAttachment = true,
            .hasDepthAttachment = false
        };

        constexpr RenderView blitRenderView{
            .view = ResolvedView {
                .colorEnabled = true,
                .depthEnabled = false
            },
            .renderTexture = nullptr
        };

        return barrierAndBeginRender(context, blitRenderView, renderTargetOptions);
    }

    bool BlitPass::ensurePipelineExists() noexcept
    {
        // We create our own graphics pipeline from a single shader module to avoid limitations of proper Materials.
        // For example, Materials always provide a vertex input layout which we do not use for a full-screen triangle blit.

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
                .colorAttachments = { m_pRenderer->getSwapchainImageFormat() },
                .colorAttachmentCount = 1u
            },                                          // no depth targets for color-only blit
            .vertexInput = {},                          // no vertex bindings or attributes for blit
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