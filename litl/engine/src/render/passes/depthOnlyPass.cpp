#include "litl-engine/render/passes/depthOnlyPass.hpp"
#include "litl-engine/render/renderManager.hpp"
#include "litl-engine/objects/material/material.hpp"

namespace litl
{
    void DepthOnlyPass::process(RenderPassContext const& context) noexcept
    {
        for (const RenderView& renderView : context.renderViews)
        {
            if (renderView.type == RenderViewType::DepthOnly)
            {
                render(context, renderView);
            }
        }
    }

    void DepthOnlyPass::render(RenderPassContext const& context, RenderView const& renderView) noexcept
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
            m_pRenderer->cmdSetViewportAndScissor(context.commandBufferHandle, createSetViewportAndScissorCommand(renderView, false));

            if (compileRenderList(renderView.sortedOpaqueEntities))
            {
                drawRenderList(context.commandBufferHandle, viewPushConstants, DrawListOptions{ .requiresMaterialProperties = false });
            }

            m_pRenderer->cmdEndRender(context.commandBufferHandle);
        }
    }

    GraphicsPipelineHandle DepthOnlyPass::resolveGraphicsPipelineHandle(Material* material) const noexcept
    {
        constexpr RenderAttachmentFormats formats = RenderAttachmentFormats::depthOnly(DataFormat::D32_SFloat);

        return material->getGraphicsPipelineHandle(MaterialVariantType::DepthOnly, formats, true);
    }
}