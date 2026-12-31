#ifndef LITL_ENGINE_RENDER_VIEW_H__
#define LITL_ENGINE_RENDER_VIEW_H__

#include <cstdint>
#include <optional>
#include <span>

#include "litl-core/math/types.hpp"
#include "litl-core/math/bounds.hpp"
#include "litl-engine/render/postProcessSettings.hpp"
#include "litl-engine/render/renderOutput.hpp"
#include "litl-engine/render/renderableEntity.hpp"
#include "litl-engine/objects/renderTexture.hpp"
#include "litl-engine/lights/shadows/shadowView.hpp"
#include "litl-engine/lights/shadows/shadowBiasSettings.hpp"
#include "litl-engine/objects/objectHandles.hpp"

namespace litl
{
    class Camera;
    struct CameraTargets;

    enum class RenderViewType : uint8_t
    {
        Camera = 0u,
        DepthOnly = 1u,
        Shadow = 2u
    };

    /// <summary>
    /// How the opaque and masked entities of a Camera view are shaded.
    /// </summary>
    enum class ShadingPath : uint8_t
    {
        Forward = 0u,       // ForwardOpaquePass draws everything
        Deferred = 1u       // GBufferPass and DeferredLightingPass, then ForwardOpaquePass draws what the G-buffer cannot represent
    };

    struct ResolvedView
    {
        mat4 viewMat{};
        mat4 projMat{};
        mat4 viewProjMat{};
        vec3 position{};
        rect2D viewport{ .offset = vec2::zero(), .extents = vec2::one() };
        bounds::Frustum frustum{};
        bool colorEnabled{ true };
        bool depthEnabled{ false };
        color clearColor{ colors::Black };
        float near{ 0.0f };
        float far{ 1.0f };

        [[nodiscard]] static ResolvedView fromCamera(Camera const& camera) noexcept;
        [[nodiscard]] static ResolvedView fromShadowView(ShadowView const& view) noexcept;
    };

    /// <summary>
    /// What a view needs to jitter its image and to blend it with that of the previous frame.
    /// </summary>
    struct TaaViewData
    {
        vec2 jitter{ vec2::zero() };                    // Pixels
        mat4 reprojection{ mat4::identity() };          // Clip space of this frame to that of the previous one, both without jitter
        mat4 previousViewProj{ mat4::identity() };      // Without jitter. Only meaningful if historyValid is set.
        float historyExposureScale{ 1.0f };             // Multiply the history with this, as it was written with the exposure of the previous frame
        bool historyValid{ false };                     // If not set, then there is no history to blend with
    };

    struct RenderView
    {
        ResolvedView view{};
        RenderTexture* renderTexture{ nullptr };

        /// <summary>
        /// The scene color that BloomPass and CompositePass read: that of the render texture, or the TAA result if hasTaa is set.
        /// Every pass before them draws into the render texture. Invalid if the view has no color.
        /// </summary>
        TextureHandle finalColor{};

        TextureHandle depthTargetOverrideHandle{};
        uint32_t depthTargetOverrideLayer{ 0u };
        std::span<RenderableEntity const> sortedOpaqueEntities{};
        std::span<RenderableEntity const> sortedTransparentEntities{};
        uint64_t perPassDataAddr{ 0ull };
        uint64_t opaqueInstanceDataAddr{ 0ull };
        uint64_t transparentInstanceDataAddr{ 0ull };

        /// <summary>
        /// The clusters that LightClusterPass writes for this view, or 0 if it has none. Then every light is evaluated for every pixel.
        /// Set before the RenderPerPassData is written. See LightClusterPass::assignClusters.
        /// </summary>
        uint64_t lightClustersAddr{ 0ull };

        RenderViewType type{ RenderViewType::Camera };
        ShadowBiasSettings shadowBias{};
        uint32_t priority{ 0u };

        /// <summary>
        /// The image that the view is part of. Not used by shadow views.
        /// </summary>
        RenderOutput output{ RenderOutput::Game };

        /// <summary>
        /// The exposure that scene color is written with. Same value as RenderPerPassData::exposure.
        /// </summary>
        float exposure{ 1.0f };

        /// <summary>
        /// The tone mapper that scene color goes through on its way to the swapchain. Not used while a debug view is shown.
        /// </summary>
        ToneMapper toneMapper{ ToneMapper::None };

        VignetteSettings vignette{};

        /// <summary>
        /// Only used if hasSsao is set.
        /// </summary>
        SsaoSettings ssao{};

        /// <summary>
        /// Only used if hasBloom is set.
        /// </summary>
        BloomSettings bloom{};

        /// <summary>
        /// The camera this view renders from. Invalid for shadow views.
        /// </summary>
        CameraHandle camera{};

        /// <summary>
        /// The camera's intermediate targets for this frame (G-buffer, SSAO, bloom, TAA history, ...), or null if the camera has none.
        /// Valid for this frame only; never keep it or its handles across frames.
        /// </summary>
        CameraTargets const* targets{ nullptr };

        /// <summary>
        /// Decided once per frame by the RenderManager, so that every pass agrees on it. A camera with the Deferred feature is still
        /// Forward while deferred shading is not available for it, see DeferredLightingPass::supportsView.
        /// </summary>
        ShadingPath shadingPath{ ShadingPath::Forward };

        /// <summary>
        /// What to show instead of the shaded scene. Always None on the Forward shading path. If set, then scene color holds plain values:
        /// nothing is drawn on top of it, and it is not tone mapped.
        /// </summary>
        DebugView debugView{ DebugView::None };

        /// <summary>
        /// Decided once per frame by the RenderManager, so that DeferredLightingPass only reads the SSAO targets in frames that SsaoPass writes them.
        /// See SsaoPass::supportsView.
        /// </summary>
        bool hasSsao{ false };

        /// <summary>
        /// Decided once per frame by the RenderManager, so that CompositePass only reads the BloomChain in frames that BloomPass writes it.
        /// See BloomPass::supportsView.
        /// </summary>
        bool hasBloom{ false };

        /// <summary>
        /// Decided once per frame by the RenderManager, before the RenderPerPassData is written. The matrices in there are jittered if this is set,
        /// but the ones in ResolvedView never are. Jitter without a TAA resolve would make the image shake.
        /// </summary>
        bool hasTaa{ false };

        /// <summary>
        /// Only used if hasTaa is set.
        /// </summary>
        TaaViewData taa{};
    };
}

#endif