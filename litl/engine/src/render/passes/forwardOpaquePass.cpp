#include "litl-engine/objects/objectPool.hpp"
#include "litl-engine/render/renderPassContext.hpp"
#include "litl-engine/render/passes/forwardOpaquePass.hpp"
#include "litl-renderer/renderer.hpp"

namespace litl
{
    void ForwardOpaquePass::process(RenderPassContext const& context) noexcept
    {
        for (const RenderView& renderView : context.renderViews)
        {
            if (renderView.type == RenderViewType::Camera)
            {
                render(context, renderView);
            }
        }
    }

    void ForwardOpaquePass::render(RenderPassContext const& context, RenderView const& renderView) noexcept
    {
        constexpr RenderTargetOptions renderTargetOptions{
            .colorLoadOp = LoadOperationType::Clear,                // Will need to change if/when ForwardOpaquePass is not the first pass to write to the camera render textures
            .colorStoreOp = StoreOperationType::Store,
            .depthLoadOp = LoadOperationType::Clear,
            .depthStoreOp = StoreOperationType::Store,              // ForwardTransparentPass tests against it
            .hasColorAttachment = true,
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
                drawRenderList(context.commandBufferHandle, viewPushConstants, DrawListOptions{ .requiresMaterialProperties = true });
            }

            m_pRenderer->cmdEndRender(context.commandBufferHandle);
        }
    }
}