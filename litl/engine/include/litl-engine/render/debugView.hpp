#ifndef LITL_ENGINE_RENDER_DEBUG_VIEW_H__
#define LITL_ENGINE_RENDER_DEBUG_VIEW_H__

#include <cstdint>
#include <string_view>

#include "litl-core/reflection/describeEnum.hpp"

namespace litl
{
    /// <summary>
    /// What DeferredLightingPass writes instead of the shaded surface. Only affects views on the Deferred shading path.
    /// Must match the DebugView constants in deferredLighting.slang.
    /// </summary>
    enum class DebugView : uint32_t
    {
        None = 0u,              // Regular shading
        BaseColor = 1u,
        Normal = 2u,            // World-space, from [-1, 1] to [0, 1]
        Roughness = 3u,
        Metallic = 4u,
        Occlusion = 5u,         // Material ambient occlusion
        Emissive = 6u,          // As stored, so already exposed
        LinearDepth = 7u,       // Near = white
        CascadeIndex = 8u,      // Red, green, blue, yellow. Gray = beyond the last cascade, or no shadows.
        Ssao = 9u,              // Screen-space ambient occlusion, without that of the material. White = not occluded, or no SSAO.
        Velocity = 10u,         // Motion of objects since the previous frame, without that of the camera. Gray = none, more red = right, more green = down.
        LightCount = 11u,       // How many point lights are evaluated. Black = none, then blue, green, yellow, and red = 32 or more.
        Count
    };
}

LITL_DESCRIBE_ENUM(litl::DebugView,
    LITL_ENUM_VALUE(None, "None"),
    LITL_ENUM_VALUE(BaseColor, "BaseColor"),
    LITL_ENUM_VALUE(Normal, "Normal"),
    LITL_ENUM_VALUE(Roughness, "Roughness"),
    LITL_ENUM_VALUE(Metallic, "Metallic"),
    LITL_ENUM_VALUE(Occlusion, "Occlusion"),
    LITL_ENUM_VALUE(Emissive, "Emissive"),
    LITL_ENUM_VALUE(LinearDepth, "LinearDepth"),
    LITL_ENUM_VALUE(CascadeIndex, "CascadeIndex"),
    LITL_ENUM_VALUE(Ssao, "Ssao"),
    LITL_ENUM_VALUE(Velocity, "Velocity"),
    LITL_ENUM_VALUE(LightCount, "LightCount"));

namespace litl
{
    /// <summary>
    /// Display name of a debug view. Returns a string literal.
    /// </summary>
    [[nodiscard]] constexpr std::string_view getDebugViewName(DebugView view) noexcept
    {
        const auto name = enumToName(view);
        return name.empty() ? "Unknown" : name;
    }
}

#endif
