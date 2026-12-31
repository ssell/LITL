#ifndef LITL_EDITOR_DISPLAY_COLOR_H__
#define LITL_EDITOR_DISPLAY_COLOR_H__

#include <array>
#include <cmath>
#include <cstddef>

#include "litl-core/math/types/color.hpp"

namespace litl::editor
{
    /// <summary>
    /// Red, green, and blue as sRGB, which is what ImGui uses. Alpha is the same for both.
    /// </summary>
    using DisplayColor = std::array<float, 4>;

    [[nodiscard]] inline float linearToDisplay(float value) noexcept
    {
        return (value <= 0.0031308f) ? (value * 12.92f) : ((1.055f * std::pow(value, 1.0f / 2.4f)) - 0.055f);
    }

    [[nodiscard]] inline float displayToLinear(float value) noexcept
    {
        return (value <= 0.04045f) ? (value / 12.92f) : std::pow((value + 0.055f) / 1.055f, 2.4f);
    }

    [[nodiscard]] inline DisplayColor toDisplayColor(color const& value) noexcept
    {
        return DisplayColor{ linearToDisplay(value.r()), linearToDisplay(value.g()), linearToDisplay(value.b()), value.a() };
    }

    /// <summary>
    /// Applies the channels that were edited. The others keep their exact value, as converting there and back would slightly change them.
    /// </summary>
    inline void applyDisplayColor(DisplayColor const& before, DisplayColor const& after, color& value) noexcept
    {
        const std::array<float*, 4> channels{ &value.r(), &value.g(), &value.b(), &value.a() };

        for (size_t i = 0u; i < channels.size(); ++i)
        {
            if (after[i] != before[i])
            {
                *channels[i] = (i < 3u) ? displayToLinear(after[i]) : after[i];
            }
        }
    }
}

#endif
