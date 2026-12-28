#ifndef LITL_ENGINE_RENDER_MANAGER_H__
#define LITL_ENGINE_RENDER_MANAGER_H__

#include <memory>
#include <queue>

#include "litl-core/authority.hpp"
#include "litl-core/services/serviceProvider.hpp"
#include "litl-renderer/renderer.hpp"
#include "litl-engine/render/renderAttachmentFormats.hpp"
#include "litl-engine/objects/objectHandles.hpp"
#include "litl-engine/render/debugView.hpp"
#include "litl-engine/render/tonemapping.hpp"

namespace litl
{
    class Engine;
    class EngineCallbacks;
    class ObjectPool;
    class Window;
    class GpuBuffer;
    class Texture;
    class RenderTexture;

    struct CullingBucket;
    struct RendererConfiguration;

    class RenderManager
    {
    public:

        RenderManager();
        ~RenderManager();

        void setup(Authority<Engine> authority, ServiceProvider& services) noexcept;
        void destroy(Authority<Engine> authority) noexcept;
        void onRender(Authority<EngineCallbacks> authority, float dt) noexcept;
        [[nodiscard]] Renderer const* getRenderer() const noexcept;
        void trackDirtyBuffer(Authority<GpuBuffer> auth, GpuBufferHandle handle) noexcept;
        void trackDirtyTexture(Authority<Texture> auth, TextureHandle handle) noexcept;

        /// <summary>
        /// Blocks until the GPU is idle.
        /// </summary>
        void halt() noexcept;
        
        /// <summary>
        /// The data format used by the scene, which may differ from the format of the swapchain.
        /// For example, for HDR lighting the scene format may be RGBA16_SFloat while the swapchain is still RGBA8_UNorm.
        /// </summary>
        [[nodiscard]] RenderAttachmentFormats getSceneRenderFormats() const noexcept;

        /// <summary>
        /// The data formats used by the renderer swapchain.
        /// </summary>
        [[nodiscard]] RenderAttachmentFormats getSwapchainRenderFormats() const noexcept;

        /// <summary>
        /// 
        /// </summary>
        [[nodiscard]] TextureHandle getDefaultTextureHandle(TextureTableReservedIndices textureIndex) const noexcept;

        /// <summary>
        /// Sets the tone map used by the final blit pass to pushes to the swapchain.
        /// </summary>
        void setToneMap(ToneMapper tonemapper) noexcept;

        /// <summary>
        /// Sets the exposure that scene color is written with. It is applied by the passes that write scene color, ahead of the tone map in the final blit pass.
        /// </summary>
        /// <param name="exposure">Linear multiplier. Negative values are clamped to 0.</param>
        void setToneMapExposure(float exposure) noexcept;

        /// <summary>
        /// Returns the tonemapper currently being used.
        /// </summary>
        [[nodiscard]] ToneMapper getToneMapper() const noexcept;

        /// <summary>
        /// Returns the exposure that scene color is currently being written with.
        /// </summary>
        [[nodiscard]] float getToneMapExposure() const noexcept;

        /// <summary>
        /// Shows part of the G-buffer (or the shadow cascades) instead of the shaded scene. Applies to every camera on the Deferred shading path.
        /// Cameras that are shaded forward are not affected. Out of range values are treated as None.
        /// </summary>
        void setDebugView(DebugView view) noexcept;

        [[nodiscard]] DebugView getDebugView() const noexcept;

        /// <summary>
        /// Releases the camera's intermediate render targets. Called by the ObjectPool when the camera is destroyed.
        /// </summary>
        void releaseCameraTargets(Authority<ObjectPool> auth, CameraHandle camera) noexcept;

        /// <summary>
        /// Starts tracking the layout and last access of a render texture component. See ResourceStateTracker.
        /// Called by the RenderTexture when the component is created, or when a resize replaces its underlying resource.
        /// </summary>
        void trackResourceState(Authority<RenderTexture> auth, TextureResourceHandle handle, uint32_t mipCount) noexcept;

        /// <summary>
        /// Stops tracking a render texture component. Called by the RenderTexture as soon as the resource is queued for destruction.
        /// </summary>
        void untrackResourceState(Authority<RenderTexture> auth, TextureResourceHandle handle) noexcept;

        /// <summary>
        /// Discards the camera's TAA history for its next frame. Call on a camera cut or teleport.
        /// </summary>
        void invalidateCameraHistory(CameraHandle camera) noexcept;

        /// <summary>
        /// Approximate GPU memory held by every camera's intermediate render targets.
        /// </summary>
        [[nodiscard]] uint64_t getCameraTargetResidentBytes() const noexcept;

    private:

        struct Impl;
        std::unique_ptr<Impl> m_pImpl;
    };
}

#endif