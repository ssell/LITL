#ifndef LITL_ENGINE_PASS_TYPE_H__
#define LITL_ENGINE_PASS_TYPE_H__

#include <cstdint>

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
}

#endif