#ifndef LITL_ENGINE_RENDER_TONEMAPPING_H__
#define LITL_ENGINE_RENDER_TONEMAPPING_H__

#include <cstdint>

#include "litl-core/reflection/describeEnum.hpp"

namespace litl
{
    enum class ToneMapper : uint32_t
    {
        None = 0u,
        ACES = 1u,
        KhronosNeutralPBR = 2u,
        Count
    };
}

LITL_DESCRIBE_ENUM(litl::ToneMapper,
    LITL_ENUM_VALUE(None, "None"),
    LITL_ENUM_VALUE(ACES, "ACES"),
    LITL_ENUM_VALUE(KhronosNeutralPBR, "KhronosNeutralPBR"));

#endif