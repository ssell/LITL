// -----------------------------------------------------------------------------------------
// [ssao.slang]
// Used by SsaoPass to calculate how much ambient light reaches each pixel. Everything runs at half resolution.
//
// Based on "Practical Real-Time Strategies for Accurate Indirect Occlusion" (Jimenez et al., 2016), better known as GTAO,
// and on Intel's XeGTAO implementation of it.
// -----------------------------------------------------------------------------------------

import litl.library;
import litl.compute;

static const uint SLICE_COUNT = 2;                  // Directions per pixel
static const uint STEP_COUNT = 3;                   // Samples to each side of a slice
static const float MAX_SCREEN_RADIUS = 0.2f;        // Part of the image height that the radius is limited to, so that the samples of nearby surfaces are not too far apart
static const float MIN_RADIUS_PIXELS = 1.0f;        // Half resolution pixels. A surface so far away that its radius is smaller than this has no occlusion.
static const float FALLOFF_RANGE = 0.6f;            // Part of the radius, from its end, over which occluders fade out
static const uint NOISE_FRAMES = 64;                // The noise repeats after this many frames, which is longer than the TAA history remembers

// Must match SsaoMode in ssaoPass.cpp
static const uint SsaoModeDownsampleDepth = 0;
static const uint SsaoModeOcclusion = 1;

// Must match SsaoArgs in ssaoPass.cpp
struct SsaoArgs
{
    uint2 outputSize;
    uint mode;                      // One of the SsaoMode constants
    float radius;                   // World units. See SsaoSettings.
    float intensity;                // See SsaoSettings.
    uint animateNoise;              // LITL_TRUE if there is TAA to average the noise over several frames. It would flicker otherwise.
};

[[vk::push_constant]] ConstantBuffer<ComputePushConstants<SsaoArgs>> _pc;

[[vk::binding(0, BindSetPerObject)]] Texture2D<float> g_Depth;          // DownsampleDepth: depth buffer. Occlusion: half resolution view depth.
[[vk::binding(1, BindSetPerObject)]] Texture2D<float4> g_Input;         // DownsampleDepth: not used. Occlusion: GBuffer1.
[[vk::binding(2, BindSetPerObject)]] RWTexture2D<float> g_Output;

/**
 * The full resolution pixel that a half resolution pixel stands for. Depth and normal both come from this pixel, so that they belong to the same surface.
 */
uint2 toFullPixel(uint2 halfPixel)
{
    return min(halfPixel * 2, uint2(_pc.passData.viewportSize) - 1);
}

float3 getPositionVS(uint2 halfPixel, float viewDepth)
{
    return reconstructPositionFromViewDepth(pixelToUV(toFullPixel(halfPixel), _pc.passData), viewDepth, _pc.passData);
}

/**
 * Interleaved gradient noise (Jimenez, 2014). Spreads evenly over any small block of pixels, which makes it easy to blur away.
 */
float getNoise(uint2 pixel)
{
    const float frame = (_pc.args.animateNoise == LITL_TRUE) ? float(_pc.frameData.frame % NOISE_FRAMES) : 0.0f;
    const float2 position = float2(pixel) + (5.588238f * frame);

    return frac(52.9829189f * frac(dot(position, float2(0.06711056f, 0.00583715f))));
}

/**
 * View depth of the half resolution pixel, or 0 if there is no surface.
 */
float downsampleDepth(uint2 pixel)
{
    const float depth = g_Depth[toFullPixel(pixel)];
    return (depth > 0.0f) ? reconstructViewDepth(depth, _pc.passData) : 0.0f;
}

/**
 * The highest point that is in the way when looking from the surface to one side of the slice, as the cosine of its angle to the view direction.
 *
 * @param sliceNormal The normal of the slice, which is a plane through the view direction
 * @param toSlice Along the surface, and moves by one unit along the slice normal. Samples are at whole pixels, which are rarely exactly in the slice.
 *                Moving them along the surface does not change how high above it they are, so a flat surface never blocks itself.
 * @param pixelOffset Half resolution pixels from the center to the end of the radius
 * @param lowestCos The horizon if nothing is in the way, which is the surface itself
 */
float findHorizonCos(uint2 pixel, float3 positionVS, float3 viewDirection, float3 sliceNormal, float3 toSlice, float2 pixelOffset, float pixelRadius, float stepNoise, float lowestCos)
{
    float horizonCos = lowestCos;

    for (uint i = 0; i < STEP_COUNT; ++i)
    {
        // More samples close by, as those matter most. Always at least one pixel away, or the surface would be compared with itself.
        const float distanceAlong = (float(i) + stepNoise) / float(STEP_COUNT);
        const float scale = max(distanceAlong * distanceAlong, 1.0f / pixelRadius);
        const int2 samplePixel = int2(round(float2(pixel) + (pixelOffset * scale)));

        if (any(samplePixel < 0) || any(samplePixel >= int2(_pc.args.outputSize)))
        {
            break;
        }

        const float sampleDepth = g_Depth[samplePixel];

        if (sampleDepth <= 0.0f)
        {
            continue;       // The background does not block anything
        }

        const float3 toPixel = getPositionVS(uint2(samplePixel), sampleDepth) - positionVS;
        const float3 toSample = toPixel - (toSlice * dot(toPixel, sliceNormal));
        const float sampleDistance = length(toSample);
        const float sampleCos = dot(toSample / max(sampleDistance, 1e-5f), viewDirection);
        const float weight = saturate((_pc.args.radius - sampleDistance) / (_pc.args.radius * FALLOFF_RANGE));

        horizonCos = max(horizonCos, lerp(lowestCos, sampleCos, weight));
    }

    return horizonCos;
}

/**
 * The part of the ambient light that reaches the pixel. 1 = all of it.
 */
float calcVisibility(uint2 pixel)
{
    const float viewDepth = g_Depth[pixel];

    if (viewDepth <= 0.0f)
    {
        return 1.0f;
    }

    PerPassData* passData = _pc.passData;
    const float4x4 projection = passData.projection;
    const bool isPerspective = (projection[3][2] != 0.0f);

    const float3 positionVS = getPositionVS(pixel, viewDepth);
    const float3 viewDirection = isPerspective ? normalize(-positionVS) : float3(0.0f, 0.0f, -1.0f);
    const float3 normalVS = normalize(mul((float3x3)passData.view, decodeOctahedral(g_Input[toFullPixel(pixel)].rg)));

    // The radius in half resolution pixels. Both axes, in case the aspect ratio of the projection is not that of the image.
    const float clipW = (projection[3][2] * viewDepth) + projection[3][3];
    float2 radiusPixels = (_pc.args.radius * 0.5f / clipW) * float2(projection[0][0], projection[1][1]) * float2(_pc.args.outputSize);
    const float maxRadius = MAX_SCREEN_RADIUS * float(_pc.args.outputSize.y);
    radiusPixels *= min(1.0f, maxRadius / max(abs(radiusPixels.y), 1e-5f));

    const float pixelRadius = min(abs(radiusPixels.x), abs(radiusPixels.y));

    if (pixelRadius < MIN_RADIUS_PIXELS)
    {
        return 1.0f;
    }

    const float sliceNoise = getNoise(pixel);
    const float stepNoise = getNoise(pixel.yx + 37);
    float visibility = 0.0f;
    float unoccluded = 0.0f;

    for (uint slice = 0; slice < SLICE_COUNT; ++slice)
    {
        // A slice is a plane through the view direction. Within it, the surface is a line, and what blocks it are two angles.
        const float phi = (PI / float(SLICE_COUNT)) * (float(slice) + sliceNoise);
        const float3 direction = float3(cos(phi), sin(phi), 0.0f);          // View space
        const float2 pixelOffset = direction.xy * radiusPixels;             // The projection flips y

        const float3 sliceTangent = direction - (dot(direction, viewDirection) * viewDirection);
        const float3 sliceNormal = normalize(cross(sliceTangent, viewDirection));
        const float3 projectedNormal = normalVS - (sliceNormal * dot(normalVS, sliceNormal));
        const float projectedLength = max(length(projectedNormal), 1e-5f);

        const float3 toSlice = (sliceNormal - (normalVS * dot(normalVS, sliceNormal))) / max(projectedLength * projectedLength, 0.05f);

        const float cosNormal = saturate(dot(projectedNormal, viewDirection) / projectedLength);
        const float normalAngle = ((dot(sliceTangent, projectedNormal) >= 0.0f) ? 1.0f : -1.0f) * acos(cosNormal);

        const float cosForward  = findHorizonCos(pixel, positionVS, viewDirection, sliceNormal, toSlice,  pixelOffset, pixelRadius, stepNoise, cos(normalAngle + (PI * 0.5f)));
        const float cosBackward = findHorizonCos(pixel, positionVS, viewDirection, sliceNormal, toSlice, -pixelOffset, pixelRadius, stepNoise, cos(normalAngle - (PI * 0.5f)));

        // Integral of the visible arc, with light from along the normal counting more
        const float2 horizons = float2(-acos(clamp(cosBackward, -1.0f, 1.0f)), acos(clamp(cosForward, -1.0f, 1.0f)));
        const float2 arcs = (cosNormal + (2.0f * horizons * sin(normalAngle)) - cos((2.0f * horizons) - normalAngle)) * 0.25f;

        visibility += projectedLength * (arcs.x + arcs.y);
        unoccluded += projectedLength * (cosNormal + (normalAngle * sin(normalAngle)));      // The same integral, with nothing in the way
    }

    // The average over all directions is 1 for a surface with nothing in the way, but that of just a few is not. Dividing by what these few
    // would be without occluders makes it exactly 1, so that flat surfaces have no noise.
    return pow(saturate(visibility / max(unoccluded, 1e-5f)), _pc.args.intensity);
}

[shader("compute")]
[numthreads(8, 8, 1)]
void computeMain(uint3 id: SV_DispatchThreadID)
{
    if (any(id.xy >= _pc.args.outputSize))
    {
        return;
    }

    g_Output[id.xy] = (_pc.args.mode == SsaoModeDownsampleDepth) ? downsampleDepth(id.xy) : calcVisibility(id.xy);
}
