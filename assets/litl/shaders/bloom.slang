// -----------------------------------------------------------------------------------------
// [bloom.slang]
// Used by BloomPass to blur the scene color into a chain of ever smaller mips, and to blend those back together. Each dispatch writes one mip.
//
// Based on "Next Generation Post Processing in Call of Duty: Advanced Warfare" (Jimenez, 2014).
// -----------------------------------------------------------------------------------------

import litl.library;
import litl.compute;

// Must match BloomMode in bloomPass.cpp
static const uint BloomModeDownsampleScene = 0;
static const uint BloomModeDownsample = 1;
static const uint BloomModeUpsample = 2;

static const float MAX_BLOOM_COLOR = 65000.0f;      // Just below the largest value that a 16-bit float can store

// Must match BloomArgs in bloomPass.cpp
struct BloomArgs
{
    uint2 outputSize;               // Pixels of the mip that is written
    float2 sourceTexelSize;         // 1 / pixels of the mip (or scene color) that is read
    uint mode;                      // One of the BloomMode constants
    float radius;                   // Upsample: weight of the wider blur. See BloomSettings::radius.
};

[[vk::push_constant]] ConstantBuffer<ComputePushConstants<BloomArgs>> _pc;

[[vk::binding(0, BindSetPerObject)]] Texture2D<float4> g_Source;            // Only has the mip that is read
[[vk::binding(1, BindSetPerObject)]] RWTexture2D<float4> g_Output;

float3 sampleSource(float2 uv, float2 texelOffset)
{
    const float2 sampleUV = uv + (texelOffset * _pc.args.sourceTexelSize);
    return g_Source.SampleLevel(getGlobalSampler(DefaultSamplerIndex_LinearClampNoMip), sampleUV, 0.0f).rgb;
}

/**
 * Samples the scene color without the values that would spread over the whole chain: NaN becomes black, and infinity a large number.
 */
float3 sampleScene(float2 uv, float2 texelOffset)
{
    const float3 color = sampleSource(uv, texelOffset);
    return any(isnan(color)) ? float3(0.0f) : clamp(color, 0.0f, MAX_BLOOM_COLOR);
}

/**
 * Average of four samples that weighs bright ones less (Karis average), so that a single very bright pixel can not dominate.
 * Without it, such a pixel becomes a large blob that flickers as the camera moves. Has no effect on an area with an even color.
 */
float3 averageKaris(float3 a, float3 b, float3 c, float3 d)
{
    static const float3 luminance = float3(0.2126f, 0.7152f, 0.0722f);
    const float4 weights = 1.0f / (1.0f + float4(dot(a, luminance), dot(b, luminance), dot(c, luminance), dot(d, luminance)));

    return ((a * weights.x) + (b * weights.y) + (c * weights.z) + (d * weights.w)) / dot(weights, float4(1.0f));
}

/**
 * 13 bilinear samples, that together form five overlapping boxes of four samples each:
 *
 *   a . b . c
 *   . j . k .        Center box:   j k l m, half of the result
 *   d . e . f        Corner boxes: a b d e, b c e f, d e g h, e f h i, an eighth each
 *   . l . m .
 *   g . h . i
 *
 * e is at the center of the output pixel, and neighboring letters in a row are two source pixels apart.
 */
float3 downsample(float2 uv)
{
    const float3 a = sampleSource(uv, float2(-2.0f, -2.0f));
    const float3 b = sampleSource(uv, float2( 0.0f, -2.0f));
    const float3 c = sampleSource(uv, float2( 2.0f, -2.0f));
    const float3 d = sampleSource(uv, float2(-2.0f,  0.0f));
    const float3 e = sampleSource(uv, float2( 0.0f,  0.0f));
    const float3 f = sampleSource(uv, float2( 2.0f,  0.0f));
    const float3 g = sampleSource(uv, float2(-2.0f,  2.0f));
    const float3 h = sampleSource(uv, float2( 0.0f,  2.0f));
    const float3 i = sampleSource(uv, float2( 2.0f,  2.0f));
    const float3 j = sampleSource(uv, float2(-1.0f, -1.0f));
    const float3 k = sampleSource(uv, float2( 1.0f, -1.0f));
    const float3 l = sampleSource(uv, float2(-1.0f,  1.0f));
    const float3 m = sampleSource(uv, float2( 1.0f,  1.0f));

    // The five boxes, summed per sample
    return ((j + k + l + m) * 0.125f) + ((a + c + g + i) * 0.03125f) + ((b + d + f + h) * 0.0625f) + (e * 0.125f);
}

/**
 * The same filter as downsample, but with invalid values removed and a Karis average for each of the boxes.
 */
float3 downsampleScene(float2 uv)
{
    const float3 a = sampleScene(uv, float2(-2.0f, -2.0f));
    const float3 b = sampleScene(uv, float2( 0.0f, -2.0f));
    const float3 c = sampleScene(uv, float2( 2.0f, -2.0f));
    const float3 d = sampleScene(uv, float2(-2.0f,  0.0f));
    const float3 e = sampleScene(uv, float2( 0.0f,  0.0f));
    const float3 f = sampleScene(uv, float2( 2.0f,  0.0f));
    const float3 g = sampleScene(uv, float2(-2.0f,  2.0f));
    const float3 h = sampleScene(uv, float2( 0.0f,  2.0f));
    const float3 i = sampleScene(uv, float2( 2.0f,  2.0f));
    const float3 j = sampleScene(uv, float2(-1.0f, -1.0f));
    const float3 k = sampleScene(uv, float2( 1.0f, -1.0f));
    const float3 l = sampleScene(uv, float2(-1.0f,  1.0f));
    const float3 m = sampleScene(uv, float2( 1.0f,  1.0f));

    return (averageKaris(j, k, l, m) * 0.5f) +
           ((averageKaris(a, b, d, e) + averageKaris(b, c, e, f) + averageKaris(d, e, g, h) + averageKaris(e, f, h, i)) * 0.125f);
}

/**
 * 3x3 tent filter (1 2 1, 2 4 2, 1 2 1) over the pixels of the source. Hides the blocks that plain bilinear upsampling leaves.
 */
float3 upsample(float2 uv)
{
    const float3 center = sampleSource(uv, float2(0.0f, 0.0f));

    const float3 edges =
        sampleSource(uv, float2( 0.0f, -1.0f)) +
        sampleSource(uv, float2(-1.0f,  0.0f)) +
        sampleSource(uv, float2( 1.0f,  0.0f)) +
        sampleSource(uv, float2( 0.0f,  1.0f));

    const float3 corners =
        sampleSource(uv, float2(-1.0f, -1.0f)) +
        sampleSource(uv, float2( 1.0f, -1.0f)) +
        sampleSource(uv, float2(-1.0f,  1.0f)) +
        sampleSource(uv, float2( 1.0f,  1.0f));

    return (center * 0.25f) + (edges * 0.125f) + (corners * 0.0625f);
}

[shader("compute")]
[numthreads(8, 8, 1)]
void computeMain(uint3 id: SV_DispatchThreadID)
{
    if (any(id.xy >= _pc.args.outputSize))
    {
        return;
    }

    const float2 uv = (float2(id.xy) + 0.5f) / float2(_pc.args.outputSize);

    float3 color;

    switch (_pc.args.mode)
    {
    case BloomModeDownsampleScene:
        color = downsampleScene(uv);
        break;

    case BloomModeUpsample:
        // A blend rather than a sum, so that the brightness does not depend on the radius or the number of mips.
        color = lerp(g_Output[id.xy].rgb, upsample(uv), _pc.args.radius);
        break;

    case BloomModeDownsample:
    default:
        color = downsample(uv);
        break;
    }

    g_Output[id.xy] = float4(color, 1.0f);
}
