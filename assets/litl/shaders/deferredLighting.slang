// -----------------------------------------------------------------------------------------
// [deferredLighting.slang]
// Used by DeferredLightingPass to shade the G-buffer into the scene color.
// It uses the same lighting functions as the forward path (see fragmentMain in lit.slang), so both produce the same image.
// -----------------------------------------------------------------------------------------

import litl.library;
import litl.compute;

// Must match DebugView in litl-engine/render/debugView.hpp
static const uint DebugViewNone = 0;
static const uint DebugViewBaseColor = 1;
static const uint DebugViewNormal = 2;
static const uint DebugViewRoughness = 3;
static const uint DebugViewMetallic = 4;
static const uint DebugViewOcclusion = 5;
static const uint DebugViewEmissive = 6;
static const uint DebugViewLinearDepth = 7;
static const uint DebugViewCascadeIndex = 8;
static const uint DebugViewSsao = 9;
static const uint DebugViewVelocity = 10;
static const uint DebugViewLightCount = 11;

static const float DEBUG_DEPTH_RANGE = 30.0f;       // View depth that is shown as black
static const float DEBUG_VELOCITY_RANGE = 16.0f;     // Pixels per frame that are shown at full strength
static const float DEBUG_LIGHT_COUNT_RANGE = 32.0f;  // Number of point lights that is shown as red

// Must match DeferredLightingArgs in deferredLightingPass.cpp
struct DeferredLightingArgs
{
    LightData* lightData;
    uint2 outputSize;               // Pixels. The whole render target, not the camera viewport.
    float4 clearColor;              // Written where there is no surface. Already exposed.
    uint debugView;                 // One of the DebugView constants
    uint hasSsao;                   // If LITL_FALSE then g_Ssao and g_SsaoDepth are not the SSAO targets
};

[[vk::push_constant]] ConstantBuffer<ComputePushConstants<DeferredLightingArgs>> _pc;

[[vk::binding(0, BindSetPerObject)]] Texture2D<float4> g_GBuffer0;
[[vk::binding(1, BindSetPerObject)]] Texture2D<float2> g_GBuffer1;
[[vk::binding(2, BindSetPerObject)]] Texture2D<float4> g_GBuffer2;
[[vk::binding(3, BindSetPerObject)]] Texture2D<float3> g_GBuffer3;
[[vk::binding(4, BindSetPerObject)]] Texture2D<float> g_Depth;
[[vk::binding(5, BindSetPerObject)]] RWTexture2D<float4> g_Output;
[[vk::binding(6, BindSetPerObject)]] Texture2D<float> g_Ssao;             // Half resolution
[[vk::binding(7, BindSetPerObject)]] Texture2D<float> g_SsaoDepth;        // Half resolution view depth
[[vk::binding(8, BindSetPerObject)]] Texture2D<float2> g_Velocity;

/**
 * The half resolution SSAO at a full resolution pixel. Blends the closest four pixels like a bilinear filter would,
 * but mostly ignores those that are on another surface, so that occlusion does not bleed over edges.
 *
 * Half resolution pixel N was calculated for full resolution pixel 2N, see toFullPixel in ssao.slang.
 */
float upsampleSsao(uint2 pixel, float viewDepth)
{
    const uint2 lastPixel = ((_pc.args.outputSize + 1) / 2) - 1;
    const uint2 base = pixel / 2;
    const float2 f = float2(pixel % 2) * 0.5f;

    float sum = 0.0f;
    float totalWeight = 0.0f;

    for (uint i = 0; i < 4; ++i)
    {
        const uint2 offset = uint2(i % 2, i / 2);
        const uint2 halfPixel = min(base + offset, lastPixel);
        const float2 bilinear = lerp(1.0f - f, f, float2(offset));
        const float error = (g_SsaoDepth[halfPixel] - viewDepth) / viewDepth;

        // Never 0, so that there is a result even if none of the four are on this surface.
        const float weight = ((bilinear.x * bilinear.y) + 0.001f) / ((error * error) + 0.0002f);

        sum += g_Ssao[halfPixel] * weight;
        totalWeight += weight;
    }

    return sum / totalWeight;
}

float3 getCascadeDebugColor(in SurfaceData surface, in ShadowInputs shadow)
{
    static const float3 colors[MAX_SHADOW_CASCADES] = { float3(1.0f, 0.2f, 0.2f), float3(0.2f, 1.0f, 0.2f), float3(0.2f, 0.4f, 1.0f), float3(1.0f, 1.0f, 0.2f) };

    float3 color = float3(0.5f);

    if (shadow.data != nullptr)
    {
        const uint cascade = calcDirectionalLightShadowCascadeIndex(shadow);

        if (cascade < min(shadow.data->cascadeCount, MAX_SHADOW_CASCADES))
        {
            color = colors[cascade];
        }
    }

    // Keep some of the surface, so that it is clear where in the scene a cascade ends.
    return color * (0.3f + (0.7f * dot(surface.baseColor, float3(0.2126f, 0.7152f, 0.0722f))));
}

/**
 * The direction that an object moves in, as red (right) and green (down). The square root keeps slow movement visible.
 */
float3 getVelocityDebugColor(float2 velocity)
{
    const float2 pixels = -velocity * float2(_pc.args.outputSize);         // Stored as where the surface came from
    const float2 strength = sqrt(saturate(abs(pixels) / DEBUG_VELOCITY_RANGE)) * sign(pixels);

    return float3((strength * 0.5f) + 0.5f, 0.5f);
}

/**
 * Heat map from black (no lights) over blue, green and yellow to red.
 */
float3 getLightCountDebugColor(uint count)
{
    static const float3 colors[5] = { float3(0.0f), float3(0.0f, 0.2f, 1.0f), float3(0.0f, 1.0f, 0.2f), float3(1.0f, 1.0f, 0.0f), float3(1.0f, 0.0f, 0.0f) };

    const float position = saturate(float(count) / DEBUG_LIGHT_COUNT_RANGE) * 4.0f;
    const uint index = min(uint(position), 3);

    return lerp(colors[index], colors[index + 1], position - float(index));
}

/**
 * The value to show for a debug view. CompositePass does not tone map it, but does encode it to sRGB.
 * Values that are not colors are decoded first to cancel that out, so a stored 0.5 shows up as 0.5 (128) on screen.
 */
float3 getDebugColor(uint debugView, in SurfaceData surface, float3 emissive, float ssao, float2 velocity, in ShadowInputs shadow, in LightClusterInputs cluster)
{
    switch (debugView)
    {
    case DebugViewBaseColor:        return surface.baseColor;
    case DebugViewNormal:           return sRGBToLinear((surface.normal * 0.5f) + 0.5f);
    case DebugViewRoughness:        return sRGBToLinear(float3(surface.roughness));
    case DebugViewMetallic:         return sRGBToLinear(float3(surface.metallic));
    case DebugViewOcclusion:        return sRGBToLinear(float3(surface.occlusion));
    case DebugViewEmissive:         return emissive;
    case DebugViewLinearDepth:      return sRGBToLinear(float3(1.0f - saturate(shadow.viewDepth / DEBUG_DEPTH_RANGE)));
    case DebugViewCascadeIndex:     return getCascadeDebugColor(surface, shadow);
    case DebugViewSsao:             return sRGBToLinear(float3(ssao));
    case DebugViewVelocity:         return sRGBToLinear(getVelocityDebugColor(velocity));
    case DebugViewLightCount:       return sRGBToLinear(getLightCountDebugColor(countPointLights(_pc.args.lightData, cluster)));
    default:                        return float3(0.0f);
    }
}

[shader("compute")]
[numthreads(8, 8, 1)]
void computeMain(uint3 id: SV_DispatchThreadID)
{
    const uint2 pixel = id.xy;

    if (any(pixel >= _pc.args.outputSize))
    {
        return;
    }

    const int3 texel = int3(int2(pixel), 0);
    const float depth = g_Depth.Load(texel);

    if (depth <= 0.0f)
    {
        // Reverse-Z: the depth is still at its clear value, so nothing was drawn here.
        g_Output[pixel] = (_pc.args.debugView == DebugViewNone) ? _pc.args.clearColor : float4(0.0f, 0.0f, 0.0f, 1.0f);
        return;
    }

    const float3 positionWS = reconstructPositionWS(pixelToUV(pixel, _pc.passData), depth, _pc.passData);
    const float3 toView = normalize(_pc.passData.cameraPosition.xyz - positionWS);
    SurfaceData surface = unpackGBuffer(g_GBuffer0.Load(texel), g_GBuffer1.Load(texel), g_GBuffer2.Load(texel), toView);

    ShadowInputs shadowInput;
    shadowInput.data = _pc.passData.shadowData;
    shadowInput.positionWS = positionWS;
    shadowInput.geometricNormal = surface.normal;
    shadowInput.viewDepth = reconstructViewDepth(depth, _pc.passData);

    const LightClusterInputs cluster = getLightClusterInputs(pixelToUV(pixel, _pc.passData), shadowInput.viewDepth, _pc.passData);

    const float3 emissive = g_GBuffer3.Load(texel);         // Already exposed
    const float ssao = (_pc.args.hasSsao == LITL_TRUE) ? upsampleSsao(pixel, shadowInput.viewDepth) : 1.0f;

    if (_pc.args.debugView != DebugViewNone)
    {
        g_Output[pixel] = float4(getDebugColor(_pc.args.debugView, surface, emissive, ssao, g_Velocity.Load(texel), shadowInput, cluster), 1.0f);
        return;
    }

    // Both describe what blocks the ambient light: the material in fine detail, SSAO for larger shapes. Multiplying them would darken creases twice.
    surface.occlusion = min(surface.occlusion, ssao);

    const float3 lighting = shadeLights(_pc.args.lightData, surface, shadowInput, cluster);
    const float3 ambient  = shadeAmbient(_pc.args.lightData, surface);

    g_Output[pixel] = float4(applyExposure(lighting + ambient, _pc.passData) + emissive, 1.0f);
}
