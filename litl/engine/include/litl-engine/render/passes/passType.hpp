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
        ForwardOpaque = 2u,
        ForwardTransparent = 3u,
        Blit = 4u,
        TestCompute = 5u,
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
        case PassType::ForwardOpaque:       return "ForwardOpaque";
        case PassType::ForwardTransparent:  return "ForwardTransparent";
        case PassType::Blit:                return "Blit";
        case PassType::TestCompute:         return "TestCompute";
        default:                            return "Unknown";
        }
    }
}

#endif