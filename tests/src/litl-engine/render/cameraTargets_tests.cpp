#include "tests.hpp"
#include "litl-engine/render/cameraTargets.hpp"
#include "litl-engine/constants.hpp"

namespace litl::tests
{
    LITL_TEST_CASE("Target Extent", "[engine::render::cameraTargets]")
    {
        REQUIRE(getCameraTargetExtent(1920u, 0u) == 1920u);
        REQUIRE(getCameraTargetExtent(1920u, 1u) == 960u);
        REQUIRE(getCameraTargetExtent(1081u, 1u) == 541u);      // Rounds up, so a half-res target covers every full-res pixel
        REQUIRE(getCameraTargetExtent(1081u, 2u) == 271u);
        REQUIRE(getCameraTargetExtent(1u, 1u) == 1u);
        REQUIRE(getCameraTargetExtent(0u, 0u) == 1u);           // Never zero
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Full Mip Chain Length", "[engine::render::cameraTargets]")
    {
        REQUIRE(getFullMipChainLength(1u, 1u) == 1u);
        REQUIRE(getFullMipChainLength(2u, 1u) == 2u);
        REQUIRE(getFullMipChainLength(1920u, 1080u) == 11u);
        REQUIRE(getFullMipChainLength(4096u, 4096u) == 13u);
        REQUIRE(getFullMipChainLength(0u, 0u) == 1u);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Bloom Mip Count", "[engine::render::cameraTargets]")
    {
        const uint32_t available = getCameraTargetMipCount(getCameraTargetDescriptor(CameraTargetId::BloomChain), 3840u, 2160u);

        REQUIRE(getBloomMipCount(270u, available) == 6u);           // 540p
        REQUIRE(getBloomMipCount(540u, available) == 7u);           // 1080p
        REQUIRE(getBloomMipCount(1080u, available) == 8u);          // 4K
        REQUIRE(getBloomMipCount(2160u, available) == 8u);          // 8K, limited by the chain

        for (uint32_t height = 8u; height < 2048u; ++height)
        {
            const uint32_t smallest = height >> (getBloomMipCount(height, available) - 1u);
            INFO(height);
            REQUIRE(smallest >= 8u);
            REQUIRE(smallest <= 15u);
        }

        REQUIRE(getBloomMipCount(1u, 1u) == 1u);
        REQUIRE(getBloomMipCount(1080u, 3u) == 3u);                 // Never more than there are
        REQUIRE(getBloomMipCount(1080u, 0u) == 0u);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Bloom Smallest Mip Weight", "[engine::render::cameraTargets]")
    {
        constexpr uint32_t available = 8u;

        // A mip that was just added has no effect yet, and is fully used right before the next one is added.
        REQUIRE(getBloomSmallestMipWeight(512u, getBloomMipCount(512u, available)) == 0.0f);
        REQUIRE(getBloomSmallestMipWeight(768u, getBloomMipCount(768u, available)) == 0.5f);
        REQUIRE(getBloomSmallestMipWeight(1023u, getBloomMipCount(1023u, available)) > 0.99f);
        REQUIRE(getBloomSmallestMipWeight(1024u, getBloomMipCount(1024u, available)) == 0.0f);

        // Fully used if there are not enough mips, and safe without any.
        REQUIRE(getBloomSmallestMipWeight(2160u, getBloomMipCount(2160u, available)) == 1.0f);
        REQUIRE(getBloomSmallestMipWeight(512u, 0u) == 0.0f);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Target Mip Count", "[engine::render::cameraTargets]")
    {
        const CameraTargetDescriptor single{ .mipCount = 1u };
        const CameraTargetDescriptor six{ .mipCount = 6u };
        const CameraTargetDescriptor full{ .mipCount = 0u };

        REQUIRE(getCameraTargetMipCount(single, 960u, 540u) == 1u);
        REQUIRE(getCameraTargetMipCount(six, 960u, 540u) == 6u);
        REQUIRE(getCameraTargetMipCount(six, 8u, 8u) == 4u);                    // Clamped to what the extent supports
        REQUIRE(getCameraTargetMipCount(full, 960u, 540u) == 10u);
        REQUIRE(getCameraTargetMipCount(full, 1u << 20u, 1u) == constants::MaxCameraTargetMips);
    } LITL_END_TEST_CASE

        LITL_TEST_CASE("Targets For Features", "[engine::render::cameraTargets]")
    {
        REQUIRE(getTargetsForFeatures(CameraFeatureFlagBits::None) == 0u);

        const CameraTargetMask deferred = getTargetsForFeatures(CameraFeatureFlagBits::Deferred);
        REQUIRE(deferred == (toTargetMask(CameraTargetId::GBuffer0) | toTargetMask(CameraTargetId::GBuffer1) | toTargetMask(CameraTargetId::GBuffer2) | toTargetMask(CameraTargetId::GBuffer3) | toTargetMask(CameraTargetId::Velocity)));

        const CameraTargetMask taa = getTargetsForFeatures(CameraFeatureFlagBits::Taa);
        REQUIRE(taa == (toTargetMask(CameraTargetId::TaaHistory0) | toTargetMask(CameraTargetId::TaaHistory1)));

        const CameraTargetMask all = getTargetsForFeatures(
            CameraFeatureFlagBits::Deferred | CameraFeatureFlagBits::Ssao | CameraFeatureFlagBits::Bloom | CameraFeatureFlagBits::Taa);

        REQUIRE(all == ((1u << CameraTargetCount) - 1u));        // Every target belongs to some feature
    } LITL_END_TEST_CASE

        LITL_TEST_CASE("Target Descriptions", "[engine::render::cameraTargets]")
    {
        for (const auto& desc : getAllCameraTargetDescriptors())
        {
            REQUIRE(desc.format != DataFormat::Undefined);
            REQUIRE(!desc.name.empty());
            REQUIRE(has_any(desc.usage, TextureUsageFlagBits::Sampled));
            REQUIRE(!has_any(desc.usage, TextureUsageFlagBits::TransferDest));      // Would give the Texture a CPU-side pixel copy

            // sRGB formats can't be storage images.
            if (has_any(desc.usage, TextureUsageFlagBits::Storage))
            {
                REQUIRE(!dataFormatIsSRGB(desc.format));
            }
        }

        REQUIRE(getCameraTargetDescriptor(CameraTargetId::TaaHistory0).persistent);
        REQUIRE(getCameraTargetDescriptor(CameraTargetId::TaaHistory1).persistent);
        REQUIRE(!getCameraTargetDescriptor(CameraTargetId::GBuffer0).persistent);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("G-Buffer Formats", "[engine::render::cameraTargets]")
    {
        const RenderAttachmentFormats formats = getGBufferRenderFormats(DataFormat::D32_SFloat);

        REQUIRE(formats.colorCount == GBufferTargets.size());
        REQUIRE(formats.depth == DataFormat::D32_SFloat);

        CameraTargetMask mask{ 0u };

        for (uint32_t i = 0u; i < constants::MaxColorAttachments; ++i)
        {
            if (i < formats.colorCount)
            {
                const CameraTargetDescriptor& desc = getCameraTargetDescriptor(GBufferTargets[i]);

                REQUIRE(formats.colors[i] == desc.format);
                REQUIRE(has_any(desc.usage, TextureUsageFlagBits::ColorAttachment));
                REQUIRE(desc.extentShift == 0u);                                        // Attachments in one pass must be the same size
                mask |= toTargetMask(GBufferTargets[i]);
            }
            else
            {
                REQUIRE(formats.colors[i] == DataFormat::Undefined);
            }
        }

        REQUIRE(mask == getTargetsForFeatures(CameraFeatureFlagBits::Deferred));
    } LITL_END_TEST_CASE

        LITL_TEST_CASE("Estimated Bytes", "[engine::render::cameraTargets]")
    {
        const CameraTargetDescriptor fullRgba8{ .format = DataFormat::RGBA8_UNorm };
        REQUIRE(estimateCameraTargetBytes(fullRgba8, 1920u, 1080u) == (1920ull * 1080ull * 4ull));

        const CameraTargetDescriptor halfR8{ .format = DataFormat::R8_UNorm, .extentShift = 1u };
        REQUIRE(estimateCameraTargetBytes(halfR8, 1920u, 1080u) == (960ull * 540ull));

        // 4x4 RGBA16F with a full chain: 4x4 + 2x2 + 1x1 texels at 8 bytes.
        const CameraTargetDescriptor chain{ .format = DataFormat::RGBA16_SFloat, .mipCount = 0u };
        REQUIRE(estimateCameraTargetBytes(chain, 4u, 4u) == ((16ull + 4ull + 1ull) * 8ull));
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("History Buffers", "[engine::render::cameraTargets]")
    {
        CameraTargets targets{};
        targets.textures[static_cast<uint32_t>(CameraTargetId::TaaHistory0)] = TextureHandle{ .index = 1u, .version = 1u };
        targets.textures[static_cast<uint32_t>(CameraTargetId::TaaHistory1)] = TextureHandle{ .index = 2u, .version = 1u };

        targets.historyIndex = 0u;
        REQUIRE(targets.getHistoryCurrent().index == 1u);
        REQUIRE(targets.getHistoryPrevious().index == 2u);

        targets.historyIndex = 1u;
        REQUIRE(targets.getHistoryCurrent().index == 2u);
        REQUIRE(targets.getHistoryPrevious().index == 1u);
    } LITL_END_TEST_CASE
}
