#ifndef LITL_ENGINE_RENDER_CAMERA_TARGETS_H__
#define LITL_ENGINE_RENDER_CAMERA_TARGETS_H__

#include <array>
#include <bit>
#include <cstdint>
#include <string_view>

#include "litl-core/enumBitFlags.hpp"
#include "litl-core/formats/dataFormats.hpp"
#include "litl-core/math/types.hpp"
#include "litl-engine/objects/objectHandles.hpp"
#include "litl-engine/render/renderAttachmentFormats.hpp"
#include "litl-renderer/enums.hpp"

namespace litl
{
    /// <summary>
    /// The intermediate render targets a camera may own, on top of its RenderTexture (scene color + depth).
    /// Each target is created only while a feature that needs it is enabled on the camera. See CameraTargetDescs and getTargetsForFeatures.
    /// </summary>
    enum class CameraTargetId : uint8_t
    {
        GBuffer0 = 0,           // Base color rgb, material occlusion
        GBuffer1,               // World normal, octahedral encoded
        GBuffer2,               // Roughness, metallic, shading model / flags
        GBuffer3,               // Emissive radiance (pre-exposed)
        Velocity,               // Screen-space motion of the surface itself, without that of the camera
        HalfDepth,              // Half resolution depth for SSAO
        SsaoRaw,                // Half resolution AO before denoising
        SsaoBlurred,            // Half resolution AO after the bilateral blur
        BloomChain,             // Half resolution mip chain
        TaaHistory0,            // TAA history ping-pong buffer 0
        TaaHistory1,            // TAA history ping-pong buffer 1
        Count
    };

    static constexpr uint32_t CameraTargetCount = static_cast<uint32_t>(CameraTargetId::Count);

    /// <summary>
    /// The targets that make up the G-buffer, in SV_Target order.
    /// Which targets a deferred camera owns, what the G-buffer pass attaches, and the formats its pipelines are created with all come from this list.
    /// </summary>
    static constexpr std::array GBufferTargets{
        CameraTargetId::GBuffer0,
        CameraTargetId::GBuffer1,
        CameraTargetId::GBuffer2,
        CameraTargetId::GBuffer3,
        CameraTargetId::Velocity
    };

    static_assert(GBufferTargets.size() <= constants::MaxColorAttachments);

    /// <summary>
    /// Set of CameraTargetIds, one bit per id.
    /// </summary>
    using CameraTargetMask = uint32_t;

    static_assert(CameraTargetCount <= 32u, "CameraTargetMask must have a bit per CameraTargetId");

    [[nodiscard]] constexpr CameraTargetMask toTargetMask(CameraTargetId id) noexcept
    {
        return CameraTargetMask{ 1u } << static_cast<uint32_t>(id);
    }

    /// <summary>
    /// Rendering features a camera can have enabled. Each feature needs a set of camera targets.
    /// </summary>
    enum class CameraFeatureFlagBits : uint32_t
    {
        None     = 0u,
        Deferred = 1u << 0u,        // G-buffer, including velocity
        Ssao     = 1u << 1u,
        Bloom    = 1u << 2u,
        Taa      = 1u << 3u
    };

    LITL_ENABLE_BITMASK(CameraFeatureFlagBits);

    using CameraFeatureFlag = CameraFeatureFlagBits;

    /// <summary>
    /// What a camera target is. One entry per CameraTargetId in CameraTargetDescs.
    /// </summary>
    struct CameraTargetDescriptor
    {
        std::string_view name{};
        DataFormat format{ DataFormat::Undefined };
        TextureUsageFlag usage{ TextureUsageFlagBits::Sampled };

        /// <summary>
        /// Size relative to the camera's render texture, as a right shift: 0 = full, 1 = half, 2 = quarter.
        /// A shift rather than a float scale, so the C++ size and a compute shader's bounds check can't disagree through rounding.
        /// </summary>
        uint8_t extentShift{ 0u };

        /// <summary>
        /// Number of mips. 0 = the full chain down to 1x1. Always clamped to what the extent supports and to MaxCameraTargetMips.
        /// </summary>
        uint8_t mipCount{ 1u };

        bool inTextureTable{ true };

        /// <summary>
        /// The contents must survive between frames (TAA history). Persistent targets are invalidated, rather than discarded, on create or resize.
        /// </summary>
        bool persistent{ false };
    };

    /// <summary>
    /// Returns all available camera target descriptors.
    /// </summary>
    /// <returns></returns>
    [[nodiscard]] std::array<CameraTargetDescriptor, CameraTargetCount> const& getAllCameraTargetDescriptors() noexcept;

    [[nodiscard]] CameraTargetDescriptor const& getCameraTargetDescriptor(CameraTargetId id) noexcept;

    /// <summary>
    /// The attachment formats of the G-buffer pass, taken from the descriptors of GBufferTargets.
    /// </summary>
    [[nodiscard]] RenderAttachmentFormats getGBufferRenderFormats(DataFormat depthFormat) noexcept;

    /// <summary>
    /// The targets each feature needs. Features may share targets; the union is what a camera gets.
    /// </summary>
    [[nodiscard]] CameraTargetMask getTargetsForFeatures(CameraFeatureFlag features) noexcept;

    /// <summary>
    /// One dimension of a target: the camera's dimension shifted down, rounded up, never below 1.
    /// </summary>
    [[nodiscard]] uint32_t getCameraTargetExtent(uint32_t fullExtent, uint8_t extentShift) noexcept;

    /// <summary>
    /// Number of mips in a full chain for the given size (down to 1x1).
    /// </summary>
    [[nodiscard]] uint32_t getFullMipChainLength(uint32_t width, uint32_t height) noexcept;

    /// <summary>
    /// The number of mips a target actually gets at the given (already shifted) size.
    /// </summary>
    [[nodiscard]] uint32_t getCameraTargetMipCount(CameraTargetDescriptor const& desc, uint32_t width, uint32_t height) noexcept;

    /// <summary>
    /// The number of BloomChain mips to use. The smallest one is always 8 to 15 pixels high (if there are enough mips),
    /// so that the widest blur covers about the same part of the image at any resolution. See also getBloomSmallestMipWeight.
    /// </summary>
    /// <param name="chainHeight">Height of the first mip of the chain, which is half that of the image.</param>
    /// <param name="availableMips">The number of mips that the chain was created with.</param>
    [[nodiscard]] uint32_t getBloomMipCount(uint32_t chainHeight, uint32_t availableMips) noexcept;

    /// <summary>
    /// How much of the smallest mip to use, on the range [0, 1]. It fades in as the image gets taller,
    /// as otherwise the glow would suddenly get twice as wide at each height where getBloomMipCount adds a mip.
    /// </summary>
    /// <param name="chainHeight">Height of the first mip of the chain, which is half that of the image.</param>
    /// <param name="mipCount">The result of getBloomMipCount.</param>
    [[nodiscard]] float getBloomSmallestMipWeight(uint32_t chainHeight, uint32_t mipCount) noexcept;

    /// <summary>
    /// Approximate GPU memory for one target at the given camera size, all mips included. Ignores driver padding and alignment.
    /// </summary>
    [[nodiscard]] uint64_t estimateCameraTargetBytes(CameraTargetDescriptor const& desc, uint32_t cameraWidth, uint32_t cameraHeight) noexcept;

    /// <summary>
    /// The targets one camera owns this frame. Owned by CameraTargetRegistry. Passes read it from their RenderView, every frame,
    /// and never keep the handles across frames.
    /// </summary>
    struct CameraTargets
    {
        std::array<TextureHandle, CameraTargetCount> textures{};

        /// <summary>
        /// Size of the camera's render texture the targets were built for. Each target applies its own extentShift to this.
        /// </summary>
        uint32_t width{ 0u };
        uint32_t height{ 0u };

        CameraFeatureFlag features{ CameraFeatureFlagBits::None };

        /// <summary>
        /// Which TAA history buffer is written this frame (0 or 1). The other one holds the previous frame's result.
        /// </summary>
        uint8_t historyIndex{ 0u };

        /// <summary>
        /// True if the previous history buffer was written last frame and may be blended.
        /// False on the first frame, after a resize or a re-enable, after invalidateHistory, and if nothing was written (see markHistoryWritten).
        /// </summary>
        bool historyValid{ false };

        /// <summary>
        /// The unjittered view-projection and the exposure that the previous history buffer was rendered with. Only meaningful if historyValid is set.
        /// </summary>
        mat4 historyViewProj{ mat4::identity() };
        float historyExposure{ 1.0f };

        [[nodiscard]] TextureHandle get(CameraTargetId id) const noexcept
        {
            return textures[static_cast<uint32_t>(id)];
        }

        [[nodiscard]] TextureHandle getHistoryCurrent() const noexcept
        {
            return get((historyIndex == 0u) ? CameraTargetId::TaaHistory0 : CameraTargetId::TaaHistory1);
        }

        [[nodiscard]] TextureHandle getHistoryPrevious() const noexcept
        {
            return get((historyIndex == 0u) ? CameraTargetId::TaaHistory1 : CameraTargetId::TaaHistory0);
        }
    };
}

#endif
