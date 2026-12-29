#include <array>
#include <cstdint>
#include <cstring>
#include <span>

#include "tests.hpp"
#include "litl-import/texture/intermediate/textureIntermediateData.hpp"

namespace litl::tests
{
    namespace
    {
        [[nodiscard]] import::TextureIntermediateData createTexture(DataFormat format, uint32_t width, uint32_t height)
        {
            import::TextureIntermediateData texture{};
            auto& descriptor = texture.getDataDescriptorWriteRef();
            descriptor.format = format;
            descriptor.width = width;
            descriptor.height = height;
            descriptor.transfer = (format == DataFormat::RGBA8_SRGB) ? TransferFunction::SRGB : TransferFunction::Linear;
            descriptor.semantic = import::TextureSemantic::BaseColor;
            descriptor.mipmaps = true;
            return texture;
        }

        [[nodiscard]] uint8_t getByte(import::TextureIntermediateData const& texture, uint32_t level, size_t index)
        {
            return static_cast<uint8_t>(texture.getPixelBytes()[texture.getTextureLevels()[level].byteOffset + index]);
        }
    }

    LITL_TEST_CASE("8-bit mipmaps are filtered as linear", "[import::texture]")
    {
        // Half black and half white, with the same split in the alpha.
        static constexpr std::array<uint8_t, 16> pixels{
            0x00, 0x00, 0x00, 0x00,     0xFF, 0xFF, 0xFF, 0xFF,
            0xFF, 0xFF, 0xFF, 0xFF,     0x00, 0x00, 0x00, 0x00
        };

        auto srgb = createTexture(DataFormat::RGBA8_SRGB, 2u, 2u);
        REQUIRE(srgb.store8BitPixels(std::as_bytes(std::span(pixels))) == true);
        REQUIRE(srgb.validate() == true);
        REQUIRE(srgb.levelsCount() == 2u);
        REQUIRE(std::memcmp(srgb.getPixelBytes().data(), pixels.data(), pixels.size()) == 0);
        REQUIRE(getByte(srgb, 1u, 0u) == 188u);         // Averaging the encoded bytes would be 128, which is far too dark
        REQUIRE(getByte(srgb, 1u, 3u) == 128u);         // Alpha is not sRGB encoded

        auto linear = createTexture(DataFormat::RGBA8_UNorm, 2u, 2u);
        REQUIRE(linear.store8BitPixels(std::as_bytes(std::span(pixels))) == true);
        REQUIRE(linear.validate() == true);
        REQUIRE(getByte(linear, 1u, 0u) == 128u);
        REQUIRE(getByte(linear, 1u, 3u) == 128u);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("8-bit mipmaps do not accumulate rounding", "[import::texture]")
    {
        std::array<uint8_t, 64> pixels{};

        for (size_t y = 0u; y < 4u; ++y)
        {
            for (size_t x = 0u; x < 4u; ++x)
            {
                // Block averages: 0.5, 0.5, 0.5, 0.25 -> bytes 1, 1, 1, 0 (0.75 if averaged again), but the true average is 0.4375.
                const bool isLastBlock = (x >= 2u) && (y >= 2u);
                const bool isSet = isLastBlock ? ((x == 2u) && (y == 2u)) : ((x % 2u) == 0u);
                pixels[((y * 4u) + x) * 4u] = isSet ? 1u : 0u;
            }
        }

        auto texture = createTexture(DataFormat::RGBA8_UNorm, 4u, 4u);
        REQUIRE(texture.store8BitPixels(std::as_bytes(std::span(pixels))) == true);
        REQUIRE(texture.validate() == true);
        REQUIRE(texture.levelsCount() == 3u);
        REQUIRE(getByte(texture, 1u, 0u) == 1u);
        REQUIRE(getByte(texture, 1u, 12u) == 0u);
        REQUIRE(getByte(texture, 2u, 0u) == 0u);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("8-bit pixels require an 8-bit format", "[import::texture]")
    {
        static constexpr std::array<uint8_t, 4> pixels{ 0x10, 0x20, 0x30, 0x40 };

        auto texture = createTexture(DataFormat::RGBA32_SFloat, 1u, 1u);
        REQUIRE(texture.store8BitPixels(std::as_bytes(std::span(pixels))) == false);
    } LITL_END_TEST_CASE
}
