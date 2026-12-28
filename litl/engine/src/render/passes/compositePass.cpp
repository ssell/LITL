#include "litl-core/math/common.hpp"
#include "litl-core/services/serviceProvider.hpp"
#include "litl-engine/assets/assetManager.hpp"
#include "litl-engine/objects/objectPool.hpp"
#include "litl-engine/render/renderManager.hpp"
#include "litl-engine/render/renderPassContext.hpp"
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

            [[nodiscard]] static CompositePushConstants create(RenderView const& renderView, Texture* color, Texture* depth, ToneMapper tonemapper, bool convertSRGB) noexcept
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
                    pushConstants.mode = static_cast<uint32_t>(Mode::DepthInfinite);
                }

                if ((renderView.type == RenderViewType::Camera) || (renderView.type == RenderViewType::DepthOnly))
                {
                    pushConstants.zNear = max(renderView.view.near, constants::epsilon);
                    pushConstants.zFar = renderView.view.far;
                }

                pushConstants.tonemapper = static_cast<uint32_t>(tonemapper);
                pushConstants.convertSRGB = convertSRGB;

                return pushConstants;
            }
        };
    }

    void CompositePass::setup(ServiceProvider& services, RenderManager& renderManager, ObjectPool& objectPool) noexcept
    {
        RenderPass::setup(services, renderManager, objectPool);
        m_pAssetManager = services.get<AssetManager>().get();
        m_shaderAssetHandle = m_pAssetManager->getShaderHandle("litl/shaders/composite");

        if (!dataFormatIsSRGB(renderManager.getRenderer()->getSwapchainImageFormat()))
        {
            // Swapchain is not a _SRGB format, so we will need to manually convert in the shader.
            m_requireManualSRGB = true;
        }
    }

    void CompositePass::process(RenderPassContext const& context) noexcept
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
        // Barrier on swapchain and then draw each view's source RT onto it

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

                    const ToneMapper tonemapper = (renderView.debugView == DebugView::None) ? renderView.toneMapper : ToneMapper::None;     // Debug views show plain values
                    const CompositePushConstants pushConstants = CompositePushConstants::create(renderView, renderViewSources.color, renderViewSources.depth, tonemapper, m_requireManualSRGB);

                    m_pRenderer->cmdSetViewportAndScissor(context.commandBufferHandle, createSetViewportAndScissorCommand(renderView, true));
                    m_pRenderer->cmdBindGraphicsPipeline(context.commandBufferHandle, m_graphicsPipelineHandle);
                    m_pRenderer->cmdPushConstants(context.commandBufferHandle, ShaderStage::All, generic_as_byte_span(&pushConstants, sizeof(CompositePushConstants)), PipelineBindType::Graphics);
                    m_pRenderer->cmdDraw(context.commandBufferHandle, 3u, 1u, 0u, 0u);
                }
            }

            m_pRenderer->cmdEndRender(context.commandBufferHandle);
        }
    }

    bool CompositePass::beginSwapchainRender(RenderPassContext const& context) noexcept
    {
        constexpr RenderTargetOptions renderTargetOptions{
            .colorLoadOp = LoadOperationType::Clear,
            .colorStoreOp = StoreOperationType::Store,
            .hasColorAttachment = true,
            .hasDepthAttachment = false
        };

        constexpr RenderView swapchainRenderView{
            .view = ResolvedView {
                .colorEnabled = true,
                .depthEnabled = false
            },
            .renderTexture = nullptr
        };

        return barrierAndBeginRender(context, swapchainRenderView, renderTargetOptions);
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
                .colorAttachments = { m_pRenderer->getSwapchainImageFormat() },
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