// -----------------------------------------------------------------------------------------
// [common.slang]
// Core shader functionality and utility for both internal and external LITL shaders.
// -----------------------------------------------------------------------------------------

module common;

public static const uint BindSetPerFrame = 0;
public static const uint BindSetPerPass = 1;
public static const uint BindSetPerMaterial = 2;
public static const uint BindSetPerObject = 3;

public static const uint  LITL_TRUE = 1u;
public static const uint  LITL_FALSE = 0u;
public static const uint  UINT32_NULL_INDEX = ~0u;
public static const float PI          = 3.14159265359f;
public static const float PI_OVER_TWO = 1.57079632679f;
public static const float ONE_OVER_PI = 0.31830988618f;
public static const float EPSILON     = 1e-6;

// Keep in sync with specializationConstants.hpp
[SpecializationConstant] public const bool LITL_SC_RENDER_OPAQUE = true;
[SpecializationConstant] public const bool LITL_SC_RENDER_MASKED = false;
[SpecializationConstant] public const bool LITL_SC_RENDER_BLENDED = false;
[SpecializationConstant] public const bool LITL_SC_RENDER_BLENDED_PREMULTIPLY = false;
[SpecializationConstant] public const bool LITL_SC_SKIP_EXPOSURE = false;             // Blend state scales the already exposed scene color (Multiply, Screen, ...)

// -----------------------------------------------------------------------------------------
// Utility Functions
// -----------------------------------------------------------------------------------------

/**
 * Calculates the vector (h) half-way inbetween the light (l) and view (v).
 *
 *       v\   |h  /l
 *         \  |  /
 *          \ | /
 *           \|/
 * -------------------------
 */
public float3 halfVector(float3 V, float3 L)
{
    return normalize(V + L);
}

// Cofactor of M: proportional to the inverse-transpose of M but without an inverse needed. Row i of cofactor(M) = cross(row[i + 1], row[i + 2])
public float3x3 cofactor(float3x3 m)
{
    return float3x3(
        cross(m[1], m[2]),
        cross(m[2], m[0]),
        cross(m[0], m[1]));
}

public float3 linearToSRGB(float3 c)
{
    const float3 lo = c * 12.92f;
    const float3 hi = 1.055f * pow(c, 1.0f / 2.4f) - 0.055f;
    return select(c <= 0.0031308f, lo, hi);
}

public float3 sRGBToLinear(float3 c)
{
    const float3 lo = c / 12.92f;
    const float3 hi = pow((c + 0.055f) / 1.055f, 2.4f);
    return select(c <= 0.04045f, lo, hi);
}
