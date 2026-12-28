#include "litl-engine/objects/material/material.hpp"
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
            if ((renderView.type == RenderViewType::Camera) && (renderView.debugView == DebugView::None))
            {
                render(context, renderView);
            }
        }
    }

    void ForwardOpaquePass::render(RenderPassContext const& context, RenderView const& renderView) noexcept
    {
        m_shadingPath = renderView.shadingPath;

        const bool isDeferred = (m_shadingPath == ShadingPath::Deferred);
        const bool hasItems = compileRenderList(renderView.sortedOpaqueEntities);

        if (isDeferred && !hasItems)
        {
            return;         // Everything went through the G-buffer. On the forward path the pass still has to run, as it is what clears the targets.
        }

        const LoadOperationType loadOp = isDeferred ? LoadOperationType::Load : LoadOperationType::Clear;

        const RenderTargetOptions renderTargetOptions{
            .colorLoadOp = loadOp,
            .colorStoreOp = StoreOperationType::Store,
            .depthLoadOp = loadOp,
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

            if (hasItems)
            {
                drawRenderList(context.commandBufferHandle, viewPushConstants, DrawListOptions{ .requiresMaterialProperties = true });
            }

            m_pRenderer->cmdEndRender(context.commandBufferHandle);
        }
    }

    bool ForwardOpaquePass::isValidRenderPassMaterial(Material const& material) const noexcept
    {
        return (m_shadingPath == ShadingPath::Forward) || !material.supportsVariant(MaterialVariantType::GBuffer);
    }
}
