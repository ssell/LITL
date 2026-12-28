#include "litl-engine/objects/objectPool.hpp"
#include "litl-engine/render/renderPassContext.hpp"
#include "litl-engine/render/passes/forwardTransparentPass.hpp"
#include "litl-renderer/renderer.hpp"

namespace litl
{
    void ForwardTransparentPass::process(RenderPassContext const& context) noexcept
    {
        for (const RenderView& renderView : context.renderViews)
        {
            if ((renderView.type == RenderViewType::Camera) && (renderView.debugView == DebugView::None))
            {
                render(context, renderView);
            }
        }
    }

    void ForwardTransparentPass::render(RenderPassContext const& context, RenderView const& renderView) noexcept
    {
        constexpr RenderTargetOptions renderTargetOptions{
            .colorLoadOp = LoadOperationType::Load,
            .colorStoreOp = StoreOperationType::Store,
            .depthLoadOp = LoadOperationType::Load,
            .depthReadOnly = true,
            .hasColorAttachment = true,
            .hasDepthAttachment = true
        };

        RenderPushConstants viewPushConstants = context.pushConstants;
        viewPushConstants.perPassDataAddr = renderView.perPassDataAddr;
        viewPushConstants.instanceDataAddr = renderView.transparentInstanceDataAddr;

        if (barrierAndBeginRender(context, renderView, renderTargetOptions))
        {
            m_pRenderer->cmdSetViewportAndScissor(context.commandBufferHandle, createSetViewportAndScissorCommand(renderView, false));

            if (compileRenderList(renderView.sortedTransparentEntities))
            {
                drawRenderList(context.commandBufferHandle, viewPushConstants, DrawListOptions{ .requiresMaterialProperties = true });
            }

            m_pRenderer->cmdEndRender(context.commandBufferHandle);
        }
    }
}