// -----------------------------------------------------------------------------------------
// [gbuffer.slang]
// Helpers for writing the G-buffer, and for reading a surface back out of it.
// -----------------------------------------------------------------------------------------

module gbuffer;

import input;
import brdf;

// The functions below are mirrored in tests/src/litl-engine/render/gbufferShader_tests.cpp. Change both together.

// -----------------------------------------------------------------------------------------
// Position Reconstruction
// -----------------------------------------------------------------------------------------

/**
 * The UV of the center of a pixel, where (0, 0) is the upper-left corner of the render target.
 * For use in compute with SV_DispatchThreadID. SV_Position already is a pixel center, so it only needs to be multiplied with invViewportSize.
 */
public float2 pixelToUV(uint2 pixel, PerPassData* passData)
{
    return (float2(pixel) + 0.5f) * passData->invViewportSize;
}

float3 unprojectDepth(float4x4 invMatrix, float2 uv, float depth)
{
    // Vulkan NDC is y-down just like UV, so there is no flip here.
    const float4 position = mul(invMatrix, float4((uv * 2.0f) - 1.0f, depth, 1.0f));
    return position.xyz / position.w;
}

/**
 * World-space position from a value in the depth buffer (reverse-Z: 1 = near, 0 = far).
 * A depth of 0 is the background. There is no surface there, so check for it first.
 */
public float3 reconstructPositionWS(float2 uv, float depth, PerPassData* passData)
{
    return unprojectDepth(passData->invViewProjection, uv, depth);
}

/**
 * View-space position from a value in the depth buffer. LH: +z forward.
 */
public float3 reconstructPositionVS(float2 uv, float depth, PerPassData* passData)
{
    return unprojectDepth(passData->invProjection, uv, depth);
}

/**
 * Distance along the view direction (positive in front of the camera) from a value in the depth buffer.
 * This is what the cascade splits are measured in, see ShadowInputs::viewDepth.
 */
public float reconstructViewDepth(float depth, PerPassData* passData)
{
    return unprojectDepth(passData->invProjection, float2(0.5f), depth).z;      // Does not depend on where in the image it is
}

/**
 * View-space position from a view depth (see reconstructViewDepth), instead of from a value in the depth buffer.
 * Cheaper than the functions above, and works for both perspective and orthographic projections.
 */
public float3 reconstructPositionFromViewDepth(float2 uv, float viewDepth, PerPassData* passData)
{
    const float4x4 projection = passData->projection;
    const float clipW = (projection[3][2] * viewDepth) + projection[3][3];
    const float2 clipXY = ((uv * 2.0f) - 1.0f) * clipW;

    // Solves clip = projection * position for x and y. The z terms are not 0 if there is TAA jitter.
    const float2 offset = (float2(projection[0][2], projection[1][2]) * viewDepth) + float2(projection[0][3], projection[1][3]);
    return float3((clipXY - offset) / float2(projection[0][0], projection[1][1]), viewDepth);
}

// -----------------------------------------------------------------------------------------
// Normal Encoding
// -----------------------------------------------------------------------------------------

// sign() returns 0 for 0, which would collapse normals that lie on an axis.
float2 signNotZero(float2 v)
{
    return select(v >= 0.0f, float2(1.0f), float2(-1.0f));
}

/**
 * Octahedral encoding of a normalized vector. Projects the sphere onto an octahedron, and unfolds that into a square.
 * Returns values on [0, 1], to be stored in a UNorm format (GBuffer1).
 */
public float2 encodeOctahedral(float3 n)
{
    const float2 p = n.xy / (abs(n.x) + abs(n.y) + abs(n.z));
    const float2 e = (n.z >= 0.0f) ? p : ((1.0f - abs(p.yx)) * signNotZero(p));     // The lower half folds out over the corners

    return (e * 0.5f) + 0.5f;
}

/**
 * Inverse of encodeOctahedral. The result is normalized.
 * Never filter the encoded values: neighbors on opposite sides of a fold do not interpolate to anything meaningful.
 */
public float3 decodeOctahedral(float2 encoded)
{
    const float2 e = (encoded * 2.0f) - 1.0f;
    const float z = 1.0f - abs(e.x) - abs(e.y);
    const float2 xy = e - (signNotZero(e) * max(-z, 0.0f));
    return normalize(float3(xy, z));
}

// -----------------------------------------------------------------------------------------
// Velocity
// -----------------------------------------------------------------------------------------

// Far enough to be outside of the image from any pixel, so that whatever looks up the previous frame rejects it.
static const float MAX_VELOCITY = 100.0f;

/**
 * How far a surface moved on screen since the previous frame because the object itself moved, as an offset in UV from where it is to where it was.
 * Exactly 0 for anything that did not move, no matter what the camera did.
 *
 * Both positions are seen by the camera of the previous frame. Add this to where the camera movement alone would put the pixel (see reproject in taa.slang).
 */
public float2 calculateVelocity(float3 positionWS, float3 previousPositionWS, PerPassData* passData)
{
    const float4 current = mul(passData->previousViewProjection, float4(positionWS, 1.0f));
    const float4 previous = mul(passData->previousViewProjection, float4(previousPositionWS, 1.0f));

    if ((current.w <= 0.0f) || (previous.w <= 0.0f))
    {
        // Behind the camera, so it was not visible
        return all(positionWS == previousPositionWS) ? float2(0.0f) : float2(MAX_VELOCITY);
    }

    return clamp(((previous.xy / previous.w) - (current.xy / current.w)) * 0.5f, -MAX_VELOCITY, MAX_VELOCITY);
}

// -----------------------------------------------------------------------------------------
// Surface Packing
// -----------------------------------------------------------------------------------------

// The largest finite value of the 10-bit blue channel of R11G11B10_UFloat.
static const float MAX_R11G11B10 = 64512.0f;

// Entry N is written to GBufferTargets[N] in cameraTargets.hpp. The formats are in cameraTargets.cpp.
public struct GBufferOutput
{
    public float4 target0 : SV_Target0;         // rgb = base color (linear here, the format encodes to sRGB), a = material occlusion
    public float2 target1 : SV_Target1;         // Octahedral world-space normal
    public float4 target2 : SV_Target2;         // r = roughness, g = metallic, ba = reserved for the shading model and flags
    public float3 target3 : SV_Target3;         // Emissive, already exposed
    public float2 target4 : SV_Target4;         // Velocity, see calculateVelocity
};

/**
 * Packs a surface for the G-buffer, along with its velocity (see calculateVelocity). SurfaceData::toView is not stored, as it follows from the position.
 */
public GBufferOutput packGBuffer(in SurfaceData surface, float2 velocity, PerPassData* passData)
{
    GBufferOutput output;

    output.target0 = float4(surface.baseColor, surface.occlusion);
    output.target1 = encodeOctahedral(surface.normal);
    output.target2 = float4(surface.roughness, surface.metallic, 0.0f, 0.0f);
    output.target3 = clamp(applyExposure(surface.emissive, passData), 0.0f, MAX_R11G11B10);
    output.target4 = velocity;

    return output;
}

/**
 * Inverse of packGBuffer, from the values loaded from targets 0 to 2.
 * SurfaceData::emissive is left at 0. Target 3 is already exposed, so add it after applyExposure instead of putting it back in the surface.
 */
public SurfaceData unpackGBuffer(float4 target0, float2 target1, float4 target2, float3 toView)
{
    SurfaceData surface;

    surface.normal    = decodeOctahedral(target1);
    surface.toView    = toView;
    surface.baseColor = target0.rgb;
    surface.occlusion = target0.a;
    surface.roughness = target2.r;
    surface.metallic  = target2.g;
    surface.emissive  = float3(0.0f);

    return surface;
}
