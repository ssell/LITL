#ifndef LITL_RENDERER_UTILITY_H__
#define LITL_RENDERER_UTILITY_H__

#include <cstdint>

namespace litl
{
    /// <summary>
    /// Packs the texture slot and sampler index together into a single 32-bit unsigned integer.
    /// The texture slot comprises the lower 24-bits while the sampler index resides in the upper 8-bits.
    /// This gives room for 16.7M textures and 256 samplers.
    /// </summary>
    [[nodiscard]] constexpr uint32_t packTextureSlotSamplerIndex(uint32_t textureSlot, uint32_t samplerIndex) noexcept
    {
        return ((samplerIndex & 0xFFu) << 24u) | (textureSlot & 0x00FFFFFF);
    }

    /// <summary>
    /// Given a packed texture slot and sampler index, extracts the texture slot from the lower 24-bits.
    /// </summary>
    [[nodiscard]] constexpr uint32_t extractTextureSlot(uint32_t packedTextureSlotSamplerIndex) noexcept
    {
        return (packedTextureSlotSamplerIndex & 0x00FFFFFFu);
    }

    /// <summary>
    /// Given a packed texture slot and sampler index, extracts the sampler index from the upper 8-bits.
    /// </summary>
    [[nodiscard]] constexpr uint32_t extractSamplerIndex(uint32_t packedTextureSlotSamplerIndex) noexcept
    {
        return (packedTextureSlotSamplerIndex >> 24u);
    }

    /// <summary>
    /// In the compute shader, for example, `[numthreads(8,8,1)]` fixes the size of one thread group at 64 threads.
    /// This number is compiled and can not be changed at runtime. Then on the CPU we specify the number of groups
    /// to dispatch with `cmdDispatch(x,y,z)`. The total threads is then `(x*8, y*8, z*1)`.
    /// 
    /// We use this utility to round up the number of groups to prevent fractional group sizes which would cause
    /// the shader to miss data. For example, if we run that `(8,8,1)` for a target of size (960,540,1) then we
    /// would get:
    /// 
    ///     960/8 = 120 groups wide
    ///     540/8 = 67.5 groups tall
    /// 
    /// That half of a group is then lost. With this helper we round it up to 68 groups tall.
    /// </summary>
    [[nodiscard]] constexpr uint32_t computeGroupCount(uint32_t extent, uint32_t groupSize) noexcept
    {
        return (extent + groupSize - 1u) / groupSize;
    }
}

#endif