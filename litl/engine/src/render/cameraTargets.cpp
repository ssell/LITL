#include <algorithm>

#include "litl-engine/render/cameraTargets.hpp"
#include "litl-engine/constants.hpp"

namespace litl
{
    namespace
    {
        /// <summary>
        /// The smallest BloomChain mip is at least this high, and less than twice as high.
        /// </summary>
        static constexpr uint32_t BloomSmallestMipHeight = 8u;

        constexpr TextureUsageFlag AttachmentUsage = TextureUsageFlagBits::ColorAttachment | TextureUsageFlagBits::Sampled;
        constexpr TextureUsageFlag StorageUsage = TextureUsageFlagBits::Storage | TextureUsageFlagBits::Sampled;

        /// <summary>
        /// The definition of every camera target, indexed by CameraTargetId.
        ///
        /// Notes on formats:
        ///     * GBuffer1 holds an octahedral normal remapped to [0, 1], see encodeOctahedral in gbuffer.slang. UNorm spreads its precision evenly over the sphere.
        ///     * SsaoRaw/SsaoBlurred (R8_UNorm) as storage images need shaderStorageImageExtendedFormats.
        ///     * BloomChain has more mips than are used at common resolutions, see getBloomMipCount.
        /// </summary>
        static constexpr std::array<CameraTargetDescriptor, CameraTargetCount> CameraTargetDescriptors{
            CameraTargetDescriptor{ .name = "GBuffer0",    .format = DataFormat::RGBA8_SRGB,       .usage = AttachmentUsage },
            CameraTargetDescriptor{ .name = "GBuffer1",    .format = DataFormat::RG16_UNorm,       .usage = AttachmentUsage },
            CameraTargetDescriptor{ .name = "GBuffer2",    .format = DataFormat::RGBA8_UNorm,      .usage = AttachmentUsage },
            CameraTargetDescriptor{ .name = "GBuffer3",    .format = DataFormat::R11G11B10_UFloat, .usage = AttachmentUsage },
            CameraTargetDescriptor{ .name = "Velocity",    .format = DataFormat::RG16_SFloat,      .usage = AttachmentUsage },
            CameraTargetDescriptor{ .name = "HalfDepth",   .format = DataFormat::R32_SFloat,       .usage = StorageUsage, .extentShift = 1u },
            CameraTargetDescriptor{ .name = "SsaoRaw",     .format = DataFormat::R8_UNorm,         .usage = StorageUsage, .extentShift = 1u },
            CameraTargetDescriptor{ .name = "SsaoBlurred", .format = DataFormat::R8_UNorm,         .usage = StorageUsage, .extentShift = 1u },
            CameraTargetDescriptor{ .name = "BloomChain",  .format = DataFormat::RGBA16_SFloat,    .usage = StorageUsage, .extentShift = 1u, .mipCount = 8u },
            CameraTargetDescriptor{ .name = "TaaHistory0", .format = DataFormat::RGBA16_SFloat,    .usage = StorageUsage, .persistent = true },
            CameraTargetDescriptor{ .name = "TaaHistory1", .format = DataFormat::RGBA16_SFloat,    .usage = StorageUsage, .persistent = true }
        };
    }

    std::array<CameraTargetDescriptor, CameraTargetCount> const& getAllCameraTargetDescriptors() noexcept
    {
        return CameraTargetDescriptors;
    }

    CameraTargetDescriptor const& getCameraTargetDescriptor(CameraTargetId id) noexcept
    {
        return CameraTargetDescriptors[static_cast<uint32_t>(id)];
    }
    
    RenderAttachmentFormats getGBufferRenderFormats(DataFormat depthFormat) noexcept
    {
        RenderAttachmentFormats formats = RenderAttachmentFormats::depthOnly(depthFormat);

        for (const CameraTargetId id : GBufferTargets)
        {
            formats.colors[formats.colorCount++] = getCameraTargetDescriptor(id).format;
        }

        return formats;
    }

    CameraTargetMask getTargetsForFeatures(CameraFeatureFlag features) noexcept
    {
        CameraTargetMask mask{ 0u };

        if (has_any(features, CameraFeatureFlagBits::Deferred))
        {
            for (const CameraTargetId id : GBufferTargets)
            {
                mask |= toTargetMask(id);
            }
        }

        if (has_any(features, CameraFeatureFlagBits::ObjectMotion))
        {
            mask |= toTargetMask(CameraTargetId::Velocity);
        }

        if (has_any(features, CameraFeatureFlagBits::Ssao))
        {
            mask |= toTargetMask(CameraTargetId::HalfDepth) | toTargetMask(CameraTargetId::SsaoRaw) | toTargetMask(CameraTargetId::SsaoBlurred);
        }

        if (has_any(features, CameraFeatureFlagBits::Bloom))
        {
            mask |= toTargetMask(CameraTargetId::BloomChain);
        }

        if (has_any(features, CameraFeatureFlagBits::Taa))
        {
            mask |= toTargetMask(CameraTargetId::TaaHistory0) | toTargetMask(CameraTargetId::TaaHistory1);
        }

        return mask;
    }

    uint32_t getCameraTargetExtent(uint32_t fullExtent, uint8_t extentShift) noexcept
    {
        const uint32_t rounding = (1u << extentShift) - 1u;
        return std::max(1u, (fullExtent + rounding) >> extentShift);
    }
    
    uint32_t getFullMipChainLength(uint32_t width, uint32_t height) noexcept
    {
        return static_cast<uint32_t>(std::bit_width(std::max({ width, height, 1u })));
    }

    uint32_t getCameraTargetMipCount(CameraTargetDescriptor const& desc, uint32_t width, uint32_t height) noexcept
    {
        const uint32_t fullChain = getFullMipChainLength(width, height);
        const uint32_t requested = (desc.mipCount == 0u) ? fullChain : desc.mipCount;

        return std::min({ requested, fullChain, constants::MaxCameraTargetMips });
    }

    uint32_t getBloomMipCount(uint32_t chainHeight, uint32_t availableMips) noexcept
    {
        constexpr uint32_t SmallestMipHeightBits = std::bit_width(BloomSmallestMipHeight);

        const uint32_t heightBits = static_cast<uint32_t>(std::bit_width(chainHeight));
        const uint32_t wanted = (heightBits > SmallestMipHeightBits) ? (heightBits - SmallestMipHeightBits + 1u) : 1u;

        return std::min(wanted, availableMips);
    }

    float getBloomSmallestMipWeight(uint32_t chainHeight, uint32_t mipCount) noexcept
    {
        if (mipCount == 0u)
        {
            return 0.0f;
        }

        // Not rounded down like the real mip, so that the weight changes smoothly.
        const float smallestMipHeight = static_cast<float>(chainHeight) / static_cast<float>(1u << (mipCount - 1u));

        return std::clamp((smallestMipHeight / static_cast<float>(BloomSmallestMipHeight)) - 1.0f, 0.0f, 1.0f);
    }

    uint64_t estimateCameraTargetBytes(CameraTargetDescriptor const& desc, uint32_t cameraWidth, uint32_t cameraHeight) noexcept
    {
        uint32_t width = getCameraTargetExtent(cameraWidth, desc.extentShift);
        uint32_t height = getCameraTargetExtent(cameraHeight, desc.extentShift);

        const uint32_t mipCount = getCameraTargetMipCount(desc, width, height);
        const uint64_t texelBytes = dataFormatSize(desc.format);

        uint64_t bytes{ 0ull };

        for (uint32_t mip = 0u; mip < mipCount; ++mip)
        {
            bytes += static_cast<uint64_t>(width) * static_cast<uint64_t>(height) * texelBytes;
            width = std::max(1u, width >> 1u);
            height = std::max(1u, height >> 1u);
        }

        return bytes;
    }
}