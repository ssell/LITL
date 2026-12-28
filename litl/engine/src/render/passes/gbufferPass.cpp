#include "litl-engine/objects/material/material.hpp"
#include "litl-engine/render/renderManager.hpp"
#include "litl-engine/render/renderPassContext.hpp"
#include "litl-engine/render/passes/gbufferPass.hpp"
#include "litl-renderer/renderer.hpp"

namespace litl
{
    namespace
    {
        [[nodiscard]] bool isDeferredView(RenderView const& renderView) noexcept
        {
            return (renderView.type == RenderViewType::Camera) &&
                   (renderView.targets != nullptr) &&
                   ((renderView.targets->features & CameraFeatureFlagBits::Deferred) == CameraFeatureFlagBits::Deferred);
        }
    }

    void GBufferPass::process(RenderPassContext const& context) noexcept
    {
        for (const RenderView& renderView : context.renderViews)
        {
            if (isDeferredView(renderView))
            {
                render(context, renderView);
            }
        }
    }

    void GBufferPass::render(RenderPassContext const& context, RenderView const& renderView) noexcept
    {
        constexpr RenderTargetOptions renderTargetOptions{
            .colorTargets = GBufferTargets,
            .colorLoadOp = LoadOperationType::Clear,
            .colorStoreOp = StoreOperationType::Store,
            .depthLoadOp = LoadOperationType::Clear,
            .depthStoreOp = StoreOperationType::Store,              // Lighting reconstructs positions from it, and later forward passes test against it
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

    GraphicsPipelineHandle GBufferPass::resolveGraphicsPipelineHandle(Material* material) const noexcept
    {
        return material->getGraphicsPipelineHandle(MaterialVariantType::GBuffer, getGBufferRenderFormats(m_pRenderManager->getSceneRenderFormats().depth), true);
    }

    bool GBufferPass::isValidRenderPassMaterial(Material const& material) const noexcept
    {
        return material.supportsVariant(MaterialVariantType::GBuffer);
    }
}
