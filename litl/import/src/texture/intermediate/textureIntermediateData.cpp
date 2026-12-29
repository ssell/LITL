#include <array>
#include <cstring>
#include <memory>
#include <vector>

#include "litl-core/formats/srgb.hpp"
#include "litl-core/math/textureUtils.hpp"
#include "litl-core/logging/logging.hpp"
#include "litl-import/texture/intermediate/textureIntermediateData.hpp"

namespace litl::import
{
    namespace
    {
        static constexpr size_t ComponentCount = 4;         // RGBA
        static constexpr size_t AlphaComponent = 3;

        [[nodiscard]] constexpr bool is8BitFormat(DataFormat format) noexcept
        {
            return (format == DataFormat::RGBA8_UNorm) || (format == DataFormat::RGBA8_SRGB);
        }

        /// <summary>
        /// Fills the destination level by averaging each 2x2 block of the source level.
        /// The loader returns the linear value of the source component at the provided index (from the start of the source level).
        /// </summary>
        template<typename LoadComponent>
        void downsampleLevel(TextureLevel const& src, TextureLevel const& dst, LoadComponent const& loadComponent, float* dstPixels) noexcept
        {
            for (uint32_t y = 0u; y < dst.height; ++y)
            {
                // Clamp handles odd source extents (e.g. 5 -> 2) and the 1-pixel-wide tail of non-square chains.
                const size_t sy0 = litl::min(y * 2u, src.height - 1u);
                const size_t sy1 = litl::min(y * 2u + 1u, src.height - 1u);

                for (uint32_t x = 0u; x < dst.width; ++x)
                {
                    const size_t sx0 = litl::min(x * 2u, src.width - 1u);
                    const size_t sx1 = litl::min(x * 2u + 1u, src.width - 1u);

                    const size_t p00 = (sy0 * src.width + sx0) * ComponentCount;
                    const size_t p10 = (sy0 * src.width + sx1) * ComponentCount;
                    const size_t p01 = (sy1 * src.width + sx0) * ComponentCount;
                    const size_t p11 = (sy1 * src.width + sx1) * ComponentCount;

                    float* const out = dstPixels + ((static_cast<size_t>(y) * dst.width + x) * ComponentCount);

                    for (size_t c = 0ull; c < ComponentCount; ++c)
                    {
                        out[c] = (loadComponent(p00 + c) + loadComponent(p10 + c) + loadComponent(p01 + c) + loadComponent(p11 + c)) * 0.25f;
                    }
                }
            }
        }

        /// <summary>
        /// Generates the mip chain of an 8-bit texture. Each level is filtered from the unrounded floats of the previous one, so that rounding does not accumulate.
        /// </summary>
        void generate8BitMipMaps(std::span<TextureLevel const> levels, std::span<std::byte> pixels, bool isSRGB) noexcept
        {
            const auto& colorTable = getByteToFloatTable(isSRGB ? TransferFunction::SRGB : TransferFunction::Linear);
            const auto& alphaTable = getByteToLinearFloatTable();       // alpha is always linear

            std::vector<float> previous;
            std::vector<float> current;

            for (size_t level = 1ull; level < levels.size(); ++level)
            {
                TextureLevel const& src = levels[level - 1ull];
                TextureLevel const& dst = levels[level];

                current.resize(dst.byteSize);                           // one byte per component

                if (level == 1ull)
                {
                    std::byte const* const srcPixels = pixels.data() + src.byteOffset;

                    downsampleLevel(src, dst, [&](size_t i) noexcept
                        {
                            auto const& table = ((i % ComponentCount) == AlphaComponent) ? alphaTable : colorTable;
                            return table[static_cast<uint8_t>(srcPixels[i])];
                        }, current.data());
                }
                else
                {
                    float const* const srcPixels = previous.data();
                    downsampleLevel(src, dst, [srcPixels](size_t i) noexcept { return srcPixels[i]; }, current.data());
                }

                std::byte* const dstPixels = pixels.data() + dst.byteOffset;

                for (size_t i = 0ull; i < current.size(); ++i)
                {
                    const bool encodeAsSRGB = isSRGB && ((i % ComponentCount) != AlphaComponent);
                    dstPixels[i] = static_cast<std::byte>(encodeAsSRGB ? linearFloatToSRGBByte(current[i]) : static_cast<uint8_t>((current[i] * 255.0f) + 0.5f));
                }

                previous.swap(current);
            }
        }
    }

    TextureDataDescriptor& TextureIntermediateData::getDataDescriptorWriteRef() noexcept
    {
        return m_dataDescriptor;
    }

    TextureDataDescriptor const& TextureIntermediateData::getDataDescriptor() const noexcept
    {
        return m_dataDescriptor;
    }

    std::vector<TextureLevel>& TextureIntermediateData::getTextureLevelsWriteRef() noexcept
    {
        return m_levels;
    }

    std::span<TextureLevel const> TextureIntermediateData::getTextureLevels() const noexcept
    {
        return m_levels;
    }

    std::vector<std::byte>& TextureIntermediateData::getPixelBytesWriteRef() noexcept
    {
        return m_pixels;
    }

    std::span<std::byte const> TextureIntermediateData::getPixelBytes() const noexcept
    {
        return m_pixels;
    }

    bool TextureIntermediateData::store8BitPixels(std::span<std::byte const> pixels) noexcept
    {
        if (!is8BitFormat(m_dataDescriptor.format))
        {
            logError("TextureIntermediateData::store8BitPixels only supports RGBA8_UNorm and RGBA8_SRGB. Format = ", static_cast<uint32_t>(m_dataDescriptor.format));
            return false;
        }

        if (pixels.size() != imageLevelBytes(DataFormat::RGBA8_UNorm, m_dataDescriptor.width, m_dataDescriptor.height, m_dataDescriptor.depth))     // This function expects the incoming pixel data to be 8-bits per channel with 4 channels (RGBA)
        {
            // Data descriptor is out-of-sync with the data being provided.
            return false;
        }

        const uint32_t textureLevelCount = mipLevelCount(m_dataDescriptor.width, m_dataDescriptor.height, m_dataDescriptor.depth);

        m_levels.clear();
        m_levels.reserve(textureLevelCount);
        m_levels.push_back(TextureLevel{
            .byteOffset = 0ull,
            .byteSize = pixels.size(),
            .width = m_dataDescriptor.width,
            .height = m_dataDescriptor.height,
            .depth = m_dataDescriptor.depth
        });

        if (m_dataDescriptor.mipmaps)
        {
            for (uint32_t i = 1u; i < textureLevelCount; ++i)
            {
                const uint32_t levelWidth = mipExtent(m_dataDescriptor.width, i);
                const uint32_t levelHeight = mipExtent(m_dataDescriptor.height, i);
                const uint32_t levelDepth = mipExtent(m_dataDescriptor.depth, i);

                m_levels.push_back(TextureLevel{
                    .byteOffset = (m_levels[i - 1].byteOffset + m_levels[i - 1].byteSize),
                    .byteSize = imageLevelBytes(m_dataDescriptor.format, levelWidth, levelHeight, levelDepth),
                    .width = levelWidth,
                    .height = levelHeight,
                    .depth = levelDepth
                });
            }
        }

        m_pixels.clear();
        m_pixels.resize(m_levels.back().byteOffset + m_levels.back().byteSize, std::byte{ 0 });

        std::memcpy(m_pixels.data(), pixels.data(), pixels.size());

        return generateMipMaps();
    }

    bool TextureIntermediateData::validate() const noexcept
    {
        // -----------------------------------------------------------------------------
        // Descriptor
        // -----------------------------------------------------------------------------

        if ((m_dataDescriptor.width == 0u) ||
            (m_dataDescriptor.height == 0u) ||
            (m_dataDescriptor.depth == 0u) ||
            (m_dataDescriptor.arrayLayers == 0u) ||
            (m_dataDescriptor.faceCount == 0u))
        {
            logError("Failed to validate TextureIntermediateData: invalid extents. Width = ", m_dataDescriptor.width, ", Height = ", m_dataDescriptor.height, ", Depth = ", m_dataDescriptor.depth, ", Layers = ", m_dataDescriptor.arrayLayers, ", Faces = ", m_dataDescriptor.faceCount, ". All must be non-zero.");
            return false;
        }

        if ((m_dataDescriptor.format != DataFormat::RGBA32_SFloat) &&
            (m_dataDescriptor.format != DataFormat::RGBA16_SFloat) &&
            (m_dataDescriptor.format != DataFormat::RGBA8_SRGB) &&
            (m_dataDescriptor.format != DataFormat::RGBA8_UNorm))
        {
            logError("Failed to validate TextureIntermediateData: unsupported format ", static_cast<uint32_t>(m_dataDescriptor.format), ". Expected RGBA32_SFloat, RGBA16_SFloat, RGBA8_SRGB, or RGBA8_UNorm.");
            return false;
        }

        if ((m_dataDescriptor.semantic == TextureSemantic::Unknown) ||
            (static_cast<uint32_t>(m_dataDescriptor.semantic) > static_cast<uint32_t>(TextureSemantic::Hdr)))
        {
            logError("Failed to validate TextureIntermediateData: invalid semantic of ", static_cast<uint32_t>(m_dataDescriptor.semantic), ".");
            return false;
        }

        if ((m_dataDescriptor.transfer != TransferFunction::Linear) &&
            (m_dataDescriptor.transfer != TransferFunction::SRGB))
        {
            logError("Failed to validate TextureIntermediateData: invalid transfer function of ", static_cast<uint32_t>(m_dataDescriptor.transfer), ".");
            return false;
        }

        // A cube map is exactly six faces; everything else is exactly one. Keeps faceCount from silently
        // disagreeing with isCubeMap, which would make every derived subresource count wrong.
        const uint32_t requiredFaceCount = (m_dataDescriptor.isCubeMap ? 6u : 1u);

        if (m_dataDescriptor.faceCount != requiredFaceCount)
        {
            logError("Failed to validate TextureIntermediateData: faceCount of ", m_dataDescriptor.faceCount, " does not match isCubeMap of ", m_dataDescriptor.isCubeMap, ". Expected ", requiredFaceCount, ".");
            return false;
        }

        // -----------------------------------------------------------------------------
        // Level Table
        // -----------------------------------------------------------------------------

        if (m_pixels.empty())
        {
            logError("Failed to validate TextureIntermediateData: empty pixels buffer.");
            return false;
        }

        if (m_levels.empty())
        {
            logError("Failed to validate TextureIntermediateData: texture levels empty. Level 0 is always required.");
            return false;
        }

        const uint32_t expectedLevelCount = (m_dataDescriptor.mipmaps ? mipLevelCount(m_dataDescriptor.width, m_dataDescriptor.height, m_dataDescriptor.depth) : 1u);

        if (m_levels.size() != static_cast<size_t>(expectedLevelCount))
        {
            logError("Failed to validate TextureIntermediateData: level count of ", m_levels.size(), " does not match the expected count of ", expectedLevelCount, " for mipmaps = ", m_dataDescriptor.mipmaps, ".");
            return false;
        }

        // Every level holds one image per array layer per cube face.
        const uint64_t subresourceCount = static_cast<uint64_t>(m_dataDescriptor.arrayLayers) * static_cast<uint64_t>(m_dataDescriptor.faceCount);

        // Each level begins on a whole texel block, which is what vkCmdCopyBufferToImage requires of bufferOffset
        // (a multiple of 4 and of the texel block size). Tight packing satisfies this for every supported format
        // as each level is a whole number of blocks, but it is checked explicitly so a hand-built level table cannot slip through.
        const uint64_t levelAlignment = dataFormatBufferCopyAlignment(m_dataDescriptor.format);

        uint64_t runningOffset = 0ull;

        for (uint32_t i = 0u; i < static_cast<uint32_t>(m_levels.size()); ++i)
        {
            TextureLevel const& level = m_levels[i];

            const uint32_t expectedWidth = mipExtent(m_dataDescriptor.width, i);
            const uint32_t expectedHeight = mipExtent(m_dataDescriptor.height, i);
            const uint32_t expectedDepth = mipExtent(m_dataDescriptor.depth, i);

            if ((level.width != expectedWidth) || (level.height != expectedHeight) || (level.depth != expectedDepth))
            {
                logError("Failed to validate TextureIntermediateData: level ", i, " has extents ", level.width, "x", level.height, "x", level.depth, " but expected ", expectedWidth, "x", expectedHeight, "x", expectedDepth, ".");
                return false;
            }

            const uint64_t expectedByteSize = imageLevelBytes(m_dataDescriptor.format, expectedWidth, expectedHeight, expectedDepth) * subresourceCount;

            if (level.byteSize != expectedByteSize)
            {
                logError("Failed to validate TextureIntermediateData: level ", i, " declares ", level.byteSize, " bytes but its extents and format require ", expectedByteSize, ".");
                return false;
            }

            // Levels tile the pixel buffer exactly: no gaps, no overlaps, in ascending order.
            if (level.byteOffset != runningOffset)
            {
                logError("Failed to validate TextureIntermediateData: level ", i, " begins at byte ", level.byteOffset, " but the preceding levels end at ", runningOffset, ".");
                return false;
            }

            if ((level.byteOffset % levelAlignment) != 0ull)
            {
                logError("Failed to validate TextureIntermediateData: level ", i, " begins at byte ", level.byteOffset, " which is not a multiple of the ", levelAlignment, " byte texel block size.");
                return false;
            }

            runningOffset += level.byteSize;
        }

        if (runningOffset != static_cast<uint64_t>(m_pixels.size()))
        {
            logError("Failed to validate TextureIntermediateData: level table covers ", runningOffset, " bytes but the pixels buffer holds ", m_pixels.size(), ".");
            return false;
        }

        return true;
    }

    uint32_t TextureIntermediateData::levelsCount() const noexcept
    {
        return static_cast<uint32_t>(m_levels.size());
    }

    bool TextureIntermediateData::generateMipMaps() noexcept
    {
        if (!m_dataDescriptor.mipmaps)
        {
            return true;
        }

        // RGBA16_SFloat is not handled as it would need half <-> float conversion.
        if ((m_dataDescriptor.format != DataFormat::RGBA32_SFloat) && !is8BitFormat(m_dataDescriptor.format))
        {
            logError("TextureIntermediateData::generateMipMaps only supports RGBA8_UNorm, RGBA8_SRGB, and RGBA32_SFloat. Format = ", static_cast<uint32_t>(m_dataDescriptor.format));
            return false;
        }

        if ((m_dataDescriptor.depth != 1u) || (m_dataDescriptor.arrayLayers != 1u) || (m_dataDescriptor.faceCount != 1u))
        {
            logError("TextureIntermediateData::generateMipMaps currently only supports single-layer 2D textures.");
            return false;
        }

        if (m_levels.size() < 2u)
        {
            return true;    // 1x1, nothing to generate
        }

        if (m_pixels.size() < (m_levels.back().byteOffset + m_levels.back().byteSize))
        {
            logError("TextureIntermediateData::generateMipMaps pixel buffer is smaller than the level chain requires.");
            return false;
        }

        if (is8BitFormat(m_dataDescriptor.format))
        {
            generate8BitMipMaps(m_levels, m_pixels, (m_dataDescriptor.format == DataFormat::RGBA8_SRGB));
            return true;
        }

        float* const pixels = reinterpret_cast<float*>(m_pixels.data());

        for (size_t level = 1u; level < m_levels.size(); ++level)
        {
            TextureLevel const& src = m_levels[level - 1u];
            TextureLevel const& dst = m_levels[level];

            float const* const srcPixels = pixels + (src.byteOffset / sizeof(float));
            downsampleLevel(src, dst, [srcPixels](size_t i) noexcept { return srcPixels[i]; }, pixels + (dst.byteOffset / sizeof(float)));
        }

        return true;
    }
}