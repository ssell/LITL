#ifndef LITL_ENGINE_RENDER_PASS_H__
#define LITL_ENGINE_RENDER_PASS_H__

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "litl-engine/render/passes/passBase.hpp"
#include "litl-engine/render/cameraTargets.hpp"
#include "litl-engine/render/renderableEntity.hpp"
#include "litl-engine/render/passes/renderPassItem.hpp"
#include "litl-renderer/commands/beginRenderCommand.hpp"
#include "litl-renderer/commands/setViewportAndScissorCommand.hpp"
#include "litl-renderer/commands/pipelineBarrierCommand.hpp"

namespace litl
{
    class Renderer;
    class Camera;
    class Texture;
    class RenderTexture;

    class RenderPass : public PassBase
    {
    public:

        virtual void setup(ServiceProvider& services, RenderManager& renderManager, ObjectPool& objectPool) noexcept override;
        virtual void destroy() noexcept override;

    protected:

        /// <summary>
        /// The underlying color and depth textures for a RenderView's camera render texture.
        /// </summary>
        struct RenderViewSources
        {
            Texture* color{ nullptr };
            Texture* depth{ nullptr };
        };

        /// <summary>
        /// The resolved attachments for one RenderView's rendering scope, plus what must be in place before it begins.
        ///
        /// Render texture components and camera targets are tracked, so they are declared as uses and the ResourceStateTracker works out their barriers.
        /// The swapchain and the shadow pool are not tracked, and use the preset barriers.
        /// </summary>
        struct RenderTargetSetup
        {
            static constexpr uint32_t MaxAttachments{ constants::MaxColorAttachments + 1u };        // colors + depth

            BeginRenderCommand beginRenderCmd{};
            std::array<PassResourceUse, MaxAttachments> trackedUses{};
            uint32_t trackedUseCount{ 0u };
            std::array<PipelineBarrierCommand, 2u> untrackedBarriers{};                             // swapchain color + (swapchain or shadow) depth
            uint32_t untrackedBarrierCount{ 0u };
            bool valid{ false };
        };

        struct RenderTargetOptions
        {
            /// <summary>
            /// The camera targets to render into, where entry N is SV_Target N (e.g. GBufferTargets).
            /// If empty, then the scene color (or the swapchain for views without a render texture) is the only color attachment.
            /// Scene color clears to the view's clear color, and camera targets clear to zero.
            /// </summary>
            std::span<CameraTargetId const> colorTargets{};

            LoadOperationType colorLoadOp{ LoadOperationType::Clear };
            StoreOperationType colorStoreOp{ StoreOperationType::Store };
            LoadOperationType depthLoadOp{ LoadOperationType::Clear };
            StoreOperationType depthStoreOp{ StoreOperationType::Store };

            /// <summary>
            /// Test against the depth without writing it. Requires a depthLoadOp of Load, and pipelines with depth writes disabled. Ignores depthStoreOp.
            /// Views that render to the swapchain or shadow pool depth stay in the writable layout, as their barriers are not tracked.
            /// </summary>
            bool depthReadOnly{ false };

            bool hasColorAttachment{ true };
            bool hasDepthAttachment{ true };
        };

        struct DrawListOptions
        {
            bool requiresMaterialProperties{ true };
        };

        [[nodiscard]] bool barrierAndBeginRender(RenderPassContext const& context, RenderView const& renderView, RenderTargetOptions const& renderTargetOptions) noexcept;
        [[nodiscard]] virtual GraphicsPipelineHandle resolveGraphicsPipelineHandle(Material* material) const noexcept;
        [[nodiscard]] bool compileRenderList(std::span<RenderableEntity const> entities) noexcept;
        [[nodiscard]] bool createRenderPassItems(RenderableEntity entity, uint32_t instanceOffset) noexcept;
        [[nodiscard]] virtual bool isValidRenderPassMaterial(Material const& material) const noexcept;
        [[nodiscard]] SetViewportAndScissorCommand createSetViewportAndScissorCommand(RenderView const& renderView, bool applyCameraViewport) const noexcept;
        void resolveSourceTextures(RenderView const& renderView, Texture** colorSource, Texture** depthSource) const noexcept;
        void gatherSourceTexturesIntoScratch(RenderPassContext const& context) noexcept;
        [[nodiscard]] RenderTargetSetup resolveRenderTarget(RenderView const& renderView, RenderTargetOptions const& options) const noexcept;
        void drawRenderList(CommandBufferHandle commandBufferHandle, RenderPushConstants pushConstants, DrawListOptions const& options) noexcept;


        const RenderManager* m_pRenderManager{ nullptr };
        const Renderer* m_pRenderer{ nullptr };
        ObjectPool* m_pObjectPool{ nullptr };
        std::vector<RenderPassItem> m_renderPassItems;
        std::vector<RenderViewSources> m_renderViewSourcesScratch;
        std::vector<PipelineBarrierCommand> m_barrierScratch;

    private:

    };
}

#endif