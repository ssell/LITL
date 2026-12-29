#ifndef LITL_CORE_FORMATS_SRGB_H__
#define LITL_CORE_FORMATS_SRGB_H__

#include <array>
#include <cstdint>

#include "litl-core/api.hpp"
#include "litl-core/math/types/color.hpp"
#include "litl-core/formats/transferFunction.hpp"

namespace litl
{
    /// <summary>
    /// Returns the pre-calculted transfer table for converting a byte value to a linear float value.
    /// </summary>
    [[nodiscard]] LITL_API std::array<float, 256> const& getByteToLinearFloatTable() noexcept;

    /// <summary>
    /// Returns the pre-calculated transfer table for converting a SRGB byte value to a linear float value.
    /// </summary>
    [[nodiscard]] LITL_API std::array<float, 256> const& getSRGBByteToLinearFloatTable() noexcept;

    /// <summary>
    /// Given a transfer function, returns a pre-calculated transfer table for all values of a uint8_t.
    /// </summary>
    [[nodiscard]] LITL_API std::array<float, 256> const& getByteToFloatTable(TransferFunction function) noexcept;

    /// <summary>
    /// Converts a single linear component to sRGB gamma space. 
    /// See: https://en.wikipedia.org/wiki/SRGB
    /// </summary>
    [[nodiscard]] LITL_API float linearFloatToSRGBFloat(float c) noexcept;

    /// <summary>
    /// Converts a single linear component to a sRGB encoded byte. Values outside of [0, 1] are clamped.
    /// Uses a pre-calculated table so it is suited for converting entire images. It is the exact inverse of getSRGBByteToLinearFloatTable.
    /// </summary>
    [[nodiscard]] LITL_API uint8_t linearFloatToSRGBByte(float c) noexcept;

    /// <summary>
    /// Converts a single sRGB gamma encoded float to a linear float.
    /// </summary>
    [[nodiscard]] LITL_API float sRGBFloatToLinearFloat(float c) noexcept;

    /// <summary>
    /// Converts a four-component linear color to sRGB color. Alpha is untouched.
    /// </summary>
    [[nodiscard]] LITL_API color linearColorToSRGBColor(color c) noexcept;
}

#endif