#ifndef LITL_ENGINE_RENDER_MANAGER_H__
#define LITL_ENGINE_RENDER_MANAGER_H__

#include <memory>
#include <queue>

#include "litl-core/api.hpp"
#include "litl-core/authority.hpp"
#include "litl-core/services/serviceProvider.hpp"
#include "litl-renderer/renderer.hpp"
#include "litl-engine/render/renderAttachmentFormats.hpp"
#include "litl-engine/objects/objectHandles.hpp"
#include "litl-engine/render/postProcessSettings.hpp"
#include "litl-engine/render/renderOutput.hpp"

namespace litl
{
    class Camera;
    class Engine;
    class EngineCallbacks;
    class ObjectPool;
    class PassBase;
    class Window;
    class GpuBuffer;
    class Texture;
    class RenderTexture;
    class TaaPass;

    struct CullingBucket;
    struct RendererConfiguration;
    struct SwapChainDimensions;

    class RenderManager
    {
    public:

        LITL_API RenderManager();
        LITL_API ~RenderManager();

        void setup(Authority<Engine> authority, ServiceProvider& services) noexcept;
        void destroy(Authority<Engine> authority) noexcept;
        void onRender(Authority<EngineCallbacks> authority, float dt) noexcept;
        [[nodiscard]] LITL_API Renderer const* getRenderer() const noexcept;
        void trackDirtyBuffer(Authority<GpuBuffer> auth, GpuBufferHandle handle) noexcept;
        void trackDirtyTexture(Authority<Texture> auth, TextureHandle handle) noexcept;

        /// <summary>
        /// Sets a pass that draws on top of the finished image, such as the UI of the editor. There can be only one.
        ///
        /// Must be called before the engine is started. The pass is set up along with those of the engine, and destroyed after the ObjectPool.
        /// The caller owns the pass, and must keep it until the engine has shut down.
        ///
        /// It is processed for every rendered frame, also if there are no cameras. RenderPassContext::renderViews is then empty.
        /// At that point the swapchain image can be drawn to, and has to be loaded (LoadOperationType::Load) to keep what is below the overlay.
        /// </summary>
        LITL_API void setOverlayPass(PassBase* pass) noexcept;

        /// <summary>
        /// Draws an output into a texture of this size, and changes its size if there already is one. The Game output is otherwise drawn into
        /// the window. With a texture the window is left empty for the overlay pass, which can show it. Used by the editor.
        ///
        /// The first call for each output must be before the first frame, starting with the Game output, and can not be undone.
        /// Later calls change the size, for which the GPU has to become idle. Only call it from the main thread, and before the frame is rendered.
        /// </summary>
        LITL_API void setOutputSize(RenderOutput output, uint32_t width, uint32_t height) noexcept;

        /// <summary>
        /// The size in pixels of an output. This is what its main camera and everything that is relative to the swapchain follows.
        /// The same as the size of the swapchain, unless setOutputSize is used.
        /// </summary>
        [[nodiscard]] LITL_API SwapChainDimensions getOutputSize(RenderOutput output) const noexcept;

        /// <summary>
        /// The texture with the finished image, or an invalid handle if it is drawn into the window. See setOutputSize.
        /// Its values are sRGB, but its format is not. So a shader that samples it gets sRGB values. The overlay pass can sample it without
        /// a barrier, but only while the output is visible.
        /// </summary>
        [[nodiscard]] LITL_API RenderTextureHandle getOutputTextureHandle(RenderOutput output) const noexcept;

        /// <summary>
        /// The cameras of an output that is not visible are not drawn. For a panel that is closed or behind another one.
        /// Has no effect on an output that is drawn into the window. Only call it from the main thread, and before the frame is rendered.
        /// </summary>
        LITL_API void setOutputVisible(RenderOutput output, bool visible) noexcept;

        /// <summary>
        /// Always false for the Editor output if it was never given a size.
        /// </summary>
        [[nodiscard]] LITL_API bool isOutputVisible(RenderOutput output) const noexcept;

        /// <summary>
        /// Blocks until the GPU is idle.
        /// </summary>
        LITL_API void halt() noexcept;
        
        /// <summary>
        /// The data format used by the scene, which may differ from the format of the swapchain.
        /// For example, for HDR lighting the scene format may be RGBA16_SFloat while the swapchain is still RGBA8_UNorm.
        /// </summary>
        [[nodiscard]] LITL_API RenderAttachmentFormats getSceneRenderFormats() const noexcept;

        /// <summary>
        /// The data formats used by the renderer swapchain.
        /// </summary>
        [[nodiscard]] LITL_API RenderAttachmentFormats getSwapchainRenderFormats() const noexcept;

        /// <summary>
        /// 
        /// </summary>
        [[nodiscard]] LITL_API TextureHandle getDefaultTextureHandle(TextureTableReservedIndices textureIndex) const noexcept;

        /// <summary>
        /// Returns the settings that the camera is rendered with: its own, or EngineConfiguration::postProcess if it has none.
        /// To change them, pass the modified settings to Camera::setPostProcessSettings.
        /// </summary>
        [[nodiscard]] LITL_API PostProcessSettings getPostProcessSettings(Camera const& camera) const noexcept;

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
        LITL_API void invalidateCameraHistory(CameraHandle camera) noexcept;

        /// <summary>
        /// Called by the TaaPass once it has recorded the write to the camera's current history buffer. See CameraTargetRegistry::markHistoryWritten.
        /// </summary>
        void markCameraHistoryWritten(Authority<TaaPass> auth, CameraHandle camera, mat4 const& viewProj, float exposure) noexcept;

        /// <summary>
        /// Approximate GPU memory held by every camera's intermediate render targets.
        /// </summary>
        [[nodiscard]] LITL_API uint64_t getCameraTargetResidentBytes() const noexcept;

    private:

        struct Impl;
        std::unique_ptr<Impl> m_pImpl;
    };
}

#endif