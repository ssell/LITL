#ifndef LITL_ENGINE_PASS_TYPE_H__
#define LITL_ENGINE_PASS_TYPE_H__

#include <cstdint>
#include <string_view>

namespace litl
{
    enum class PassType : uint8_t
    {
        Shadow = 0u,
        DepthOnly = 1u,
        GBuffer = 2u,
        Ssao = 3u,
        DeferredLighting = 4u,
        ForwardOpaque = 5u,
        ForwardTransparent = 6u,
        Taa = 7u,
        Bloom = 8u,
        Composite = 9u,
        TestCompute = 10u,
        Count
    };

    /// <summary>
    /// Display name of a pass, used for GPU timestamp scopes and logs. Returns a string literal.
    /// </summary>
    [[nodiscard]] constexpr std::string_view getPassName(PassType type) noexcept
    {
        switch (type)
        {
        case PassType::Shadow:              return "Shadow";
        case PassType::DepthOnly:           return "DepthOnly";
        case PassType::GBuffer:             return "GBuffer";
        case PassType::Ssao:                return "SSAO";
        case PassType::DeferredLighting:    return "DeferredLighting";
        case PassType::ForwardOpaque:       return "ForwardOpaque";
        case PassType::ForwardTransparent:  return "ForwardTransparent";
        case PassType::Taa:                 return "TAA";
        case PassType::Bloom:               return "Bloom";
        case PassType::Composite:           return "Composite";
        case PassType::TestCompute:         return "TestCompute";
        default:                            return "Unknown";
        }
    }
}

#endif