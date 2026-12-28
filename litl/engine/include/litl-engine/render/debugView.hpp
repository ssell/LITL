#ifndef LITL_ENGINE_RENDER_DEBUG_VIEW_H__
#define LITL_ENGINE_RENDER_DEBUG_VIEW_H__

#include <cstdint>
#include <string_view>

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

    /// <summary>
    /// Display name of a debug view. Returns a string literal.
    /// </summary>
    [[nodiscard]] constexpr std::string_view getDebugViewName(DebugView view) noexcept
    {
        switch (view)
        {
        case DebugView::None:           return "None";
        case DebugView::BaseColor:      return "BaseColor";
        case DebugView::Normal:         return "Normal";
        case DebugView::Roughness:      return "Roughness";
        case DebugView::Metallic:       return "Metallic";
        case DebugView::Occlusion:      return "Occlusion";
        case DebugView::Emissive:       return "Emissive";
        case DebugView::LinearDepth:    return "LinearDepth";
        case DebugView::CascadeIndex:   return "CascadeIndex";
        case DebugView::Ssao:           return "Ssao";
        case DebugView::Velocity:       return "Velocity";
        case DebugView::LightCount:     return "LightCount";
        default:                        return "Unknown";
        }
    }
}

#endif
