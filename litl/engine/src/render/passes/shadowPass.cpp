#include "litl-engine/render/passes/shadowPass.hpp"
#include "litl-engine/render/renderManager.hpp"
#include "litl-engine/objects/objectPool.hpp"

namespace litl
{
    void ShadowPass::process(RenderPassContext const& context) noexcept
    {
        // Render into the shadow maps
        for (const RenderView& renderView : context.renderViews)
        {
            if (renderView.type == RenderViewType::Shadow)
            {
                render(context, renderView);
            }
        }

        // Barrier the shadow maps
        for (const RenderView& renderView : context.renderViews)
        {
            if (renderView.type != RenderViewType::Shadow)
            {
                continue;
            }

            const Texture* shadowPoolTexture = m_pObjectPool->getTexture(renderView.depthTargetOverrideHandle);

            if (shadowPoolTexture == nullptr)
            {
                continue;
            }

            m_pRenderer->cmdPipelineBarrier(context.commandBufferHandle, PipelineBarrierCommand::copyWithTexture(
                PipelineBarrierDepthToShaderRead,
                shadowPoolTexture->getTextureResourceHandle(),
                renderView.depthTargetOverrideLayer,
                1u));
        }
    }

    void ShadowPass::render(RenderPassContext const& context, RenderView const& renderView) noexcept
    {
        constexpr RenderTargetOptions renderTargetOptions{
            .depthLoadOp = LoadOperationType::Clear,
            .depthStoreOp = StoreOperationType::Store,
            .hasColorAttachment = false,
            .hasDepthAttachment = true
        };

        RenderPushConstants viewPushConstants = context.pushConstants;
        viewPushConstants.perPassDataAddr = renderView.perPassDataAddr;
        viewPushConstants.instanceDataAddr = renderView.opaqueInstanceDataAddr;

        if (barrierAndBeginRender(context, renderView, renderTargetOptions))
        {
            constexpr SetViewportAndScissorCommand setViewportScissorCmd{
                .setViewport = SetViewportCommand {
                    .region = rect2D {
                        .offset = vec2::zero(),
                        .extents = vec2::one()
                    },
                    .minDepth = 0.0f,
                    .maxDepth = 1.0f
                },
                .setScissor = SetScissorCommand {
                    .region = rect2D {
                        .offset = vec2::zero(),
                        .extents = vec2::one()
                    }
                }
            };

            m_pRenderer->cmdSetViewportAndScissor(context.commandBufferHandle, setViewportScissorCmd);
            m_pRenderer->cmdSetDepthBias(context.commandBufferHandle, renderView.shadowBias.depthBiasConstantFactor, renderView.shadowBias.depthBiasClamp, renderView.shadowBias.depthBiasSlopeFactor);

            if (compileRenderList(renderView.sortedOpaqueEntities))
            {
                drawRenderList(context.commandBufferHandle, viewPushConstants, DrawListOptions{ .requiresMaterialProperties = false });
            }

            m_pRenderer->cmdEndRender(context.commandBufferHandle);
        }
    }

    GraphicsPipelineHandle ShadowPass::resolveGraphicsPipelineHandle(Material* material) const noexcept
    {
        constexpr RenderAttachmentFormats formats = RenderAttachmentFormats::depthOnly(DataFormat::D32_SFloat);

        return material->getGraphicsPipelineHandle(MaterialVariantType::Shadow, formats, true);
    }

    bool ShadowPass::isValidRenderPassMaterial(Material const& material) const noexcept
    {
        return material.getCastsShadows();
    }
}