// -----------------------------------------------------------------------------------------
// [taa.slang]
// Used by TaaPass to blend the scene color, which is jittered by less than a pixel each frame, with the result of the previous frame.
// Over several frames that averages many samples per pixel.
//
// Based on "High Quality Temporal Supersampling" (Karis, 2014) and "An Excursion in Temporal Supersampling" (Salvi, 2016).
// -----------------------------------------------------------------------------------------

import litl.library;
import litl.compute;

static const float HISTORY_WEIGHT = 0.9f;           // The rest is the new frame. Higher is smoother, but takes longer to adapt.
static const float CLIP_DEVIATIONS = 1.25f;         // How far the history may be from the colors around the pixel. Lower leaves less of a trail, but shimmers more.
static const float MAX_TAA_COLOR = 65000.0f;        // Just below the largest value that a 16-bit float can store
static const float MIN_OBJECT_SPEED = 0.01f;         // In pixels per frame. Anything slower counts as not moving.

// Must match TaaArgs in taaPass.cpp
struct TaaArgs
{
    float4x4 reprojection;          // Clip space of this frame to that of the previous one, both without jitter
    uint2 outputSize;
    float historyExposureScale;     // The history was exposed for the previous frame
    uint historyValid;              // If LITL_FALSE then the contents of g_History are undefined
    uint hasVelocity;               // If LITL_FALSE then g_Velocity is not the velocity target, and only the camera is followed
};

[[vk::push_constant]] ConstantBuffer<ComputePushConstants<TaaArgs>> _pc;

[[vk::binding(0, BindSetPerObject)]] Texture2D<float4> g_SceneColor;
[[vk::binding(1, BindSetPerObject)]] Texture2D<float> g_Depth;
[[vk::binding(2, BindSetPerObject)]] Texture2D<float4> g_History;           // rgb = color, a = speed of the object at the pixel, see wasUncovered
[[vk::binding(3, BindSetPerObject)]] RWTexture2D<float4> g_Output;
[[vk::binding(4, BindSetPerObject)]] Texture2D<float2> g_Velocity;

// -----------------------------------------------------------------------------------------
// Color
// -----------------------------------------------------------------------------------------

float getLuminance(float3 color)
{
    return dot(color, float3(0.2126f, 0.7152f, 0.0722f));
}

/**
 * Compresses a color to [0, 1), so that a few very bright samples can not outweigh all others and make an edge look jagged again.
 * Blending compressed colors is the same as weighing each color by 1 / (1 + luminance).
 */
float3 compress(float3 color)
{
    return color / (1.0f + getLuminance(color));
}

float3 decompress(float3 color)
{
    return color / max(1.0f - getLuminance(color), 1.0f / MAX_TAA_COLOR);
}

// Brightness is separate from color in YCoCg, which makes for a tighter box around similar colors than RGB does.
float3 toYCoCg(float3 color)
{
    return float3(
        dot(color, float3( 0.25f, 0.5f,  0.25f)),
        dot(color, float3( 0.5f,  0.0f, -0.5f)),
        dot(color, float3(-0.25f, 0.5f, -0.25f)));
}

float3 fromYCoCg(float3 color)
{
    return float3(color.x + color.y - color.z, color.x + color.z, color.x - color.y - color.z);
}

/**
 * The scene color, compressed. An invalid value would otherwise stay in the history forever.
 */
float3 loadScene(int2 pixel)
{
    const float3 color = g_SceneColor[pixel].rgb;
    return compress(any(isnan(color)) ? float3(0.0f) : clamp(color, 0.0f, MAX_TAA_COLOR));
}

// -----------------------------------------------------------------------------------------
// History
// -----------------------------------------------------------------------------------------

/**
 * Where the surface seen at uv was in the previous frame if only the camera moved. Returns false if that was behind the camera.
 *
 * Uses the center of the pixel, and not the jittered position that was drawn. The history has no jitter,
 * so with a still camera this has to return uv itself.
 */
bool reproject(float2 uv, float depth, out float2 previousUV)
{
    // A depth of 0 (the background) needs no special case, as nothing is divided by w until the end.
    const float4 previous = mul(_pc.args.reprojection, float4((uv * 2.0f) - 1.0f, depth, 1.0f));

    if (previous.w <= 0.0f)
    {
        previousUV = uv;
        return false;
    }

    previousUV = ((previous.xy / previous.w) + 1.0f) * 0.5f;
    return true;
}

/**
 * Samples the history with a Catmull-Rom filter, which stays sharp where bilinear blurs a bit more every frame that the camera moves.
 * 16 pixels in 5 bilinear samples. The four corners are left out, as they hardly contribute.
 */
float3 sampleHistory(float2 uv)
{
    const float2 size = float2(_pc.args.outputSize);
    const float2 position = uv * size;
    const float2 center = floor(position - 0.5f) + 0.5f;        // Of the upper-left of the middle four pixels
    const float2 f = position - center;

    const float2 w0 = f * (-0.5f + (f * (1.0f - (0.5f * f))));
    const float2 w1 = 1.0f + (f * f * (-2.5f + (1.5f * f)));
    const float2 w2 = f * (0.5f + (f * (2.0f - (1.5f * f))));
    const float2 w3 = f * f * (-0.5f + (0.5f * f));

    // The middle two are combined into a single bilinear sample
    const float2 w12 = w1 + w2;
    const float2 uv0 = (center - 1.0f) / size;
    const float2 uv3 = (center + 2.0f) / size;
    const float2 uv12 = (center + (w2 / w12)) / size;

    const SamplerState linearClamp = getGlobalSampler(DefaultSamplerIndex_LinearClampNoMip);

    const float weightCenter = w12.x * w12.y;
    const float weightLeft = w0.x * w12.y;
    const float weightRight = w3.x * w12.y;
    const float weightUp = w12.x * w0.y;
    const float weightDown = w12.x * w3.y;

    const float3 sum =
        (g_History.SampleLevel(linearClamp, uv12, 0.0f).rgb * weightCenter) +
        (g_History.SampleLevel(linearClamp, float2(uv0.x, uv12.y), 0.0f).rgb * weightLeft) +
        (g_History.SampleLevel(linearClamp, float2(uv3.x, uv12.y), 0.0f).rgb * weightRight) +
        (g_History.SampleLevel(linearClamp, float2(uv12.x, uv0.y), 0.0f).rgb * weightUp) +
        (g_History.SampleLevel(linearClamp, float2(uv12.x, uv3.y), 0.0f).rgb * weightDown);

    // The filter has negative weights, so it can go below 0 next to something bright
    return max(sum / (weightCenter + weightLeft + weightRight + weightUp + weightDown), 0.0f);
}

/**
 * Moves a color towards the center of a box until it is inside.
 */
float3 clipToBox(float3 color, float3 center, float3 extents)
{
    const float3 offset = color - center;
    const float3 ratio = abs(offset) / max(extents, 1e-5f);
    const float largest = max(ratio.x, max(ratio.y, ratio.z));

    return (largest > 1.0f) ? (center + (offset / largest)) : color;
}

/**
 * Was there an object in the previous frame that has since moved on? Whatever it left in the history has nothing to do with the surface that is there now.
 *
 * Clipping alone misses this if the surface has a coarse pattern, as the color of the object may then be within the range of the colors around the pixel.
 * Only knows about the movement of the objects themselves, and not of the camera. So nothing is ever uncovered in a static scene, and it can not cause shimmer.
 */
bool wasUncovered(float2 previousUV, float objectSpeed)
{
    const int2 previousPixel = min(int2(previousUV * float2(_pc.args.outputSize)), int2(_pc.args.outputSize) - 1);
    const float previousSpeed = g_History[previousPixel].a;

    // Not just any difference, as the speed of an object is never exactly the same in two frames.
    return (previousSpeed > MIN_OBJECT_SPEED) && (objectSpeed < (previousSpeed * 0.25f));
}

// -----------------------------------------------------------------------------------------
// Resolve
// -----------------------------------------------------------------------------------------

[shader("compute")]
[numthreads(8, 8, 1)]
void computeMain(uint3 id: SV_DispatchThreadID)
{
    if (any(id.xy >= _pc.args.outputSize))
    {
        return;
    }

    const int2 pixel = int2(id.xy);
    const int2 lastPixel = int2(_pc.args.outputSize) - 1;
    const float2 texelSize = 1.0f / float2(_pc.args.outputSize);

    float3 color = loadScene(pixel);
    float objectSpeed = 0.0f;       // In pixels per frame, without the movement of the camera

    if (_pc.args.historyValid == LITL_TRUE)
    {
        float3 mean = float3(0.0f);
        float3 meanOfSquares = float3(0.0f);
        float closestDepth = -1.0f;
        int2 closestPixel = pixel;

        for (int y = -1; y <= 1; ++y)
        {
            for (int x = -1; x <= 1; ++x)
            {
                const int2 neighbor = clamp(pixel + int2(x, y), int2(0), lastPixel);
                const float3 neighborColor = toYCoCg(loadScene(neighbor));
                const float depth = g_Depth[neighbor];

                mean += neighborColor;
                meanOfSquares += neighborColor * neighborColor;

                if (depth > closestDepth)       // Reverse-Z
                {
                    closestDepth = depth;
                    closestPixel = neighbor;
                }
            }
        }

        mean /= 9.0f;
        meanOfSquares /= 9.0f;

        // Follow the movement of the closest surface, so that the smooth edge of an object moves along with it instead of with the background.
        const float2 uv = (float2(pixel) + 0.5f) * texelSize;
        const float2 closestUV = (float2(closestPixel) + 0.5f) * texelSize;
        float2 closestPreviousUV;

        const bool wasInFront = reproject(closestUV, closestDepth, closestPreviousUV);

        if (_pc.args.hasVelocity == LITL_TRUE)
        {
            // The movement of the object itself, on top of that of the camera. See calculateVelocity in gbuffer.slang.
            const float2 velocity = g_Velocity[closestPixel];

            closestPreviousUV += velocity;
            objectSpeed = length(velocity * float2(_pc.args.outputSize));
        }

        const float2 previousUV = uv + (closestPreviousUV - closestUV);

        if (wasInFront && all(previousUV >= 0.0f) && all(previousUV <= 1.0f) && !wasUncovered(previousUV, objectSpeed))
        {
            // Something else may still have been here in the previous frame. Its color is then usually unlike anything around the pixel now.
            const float3 deviation = sqrt(max(meanOfSquares - (mean * mean), 0.0f));
            float3 history = compress(min(sampleHistory(previousUV) * _pc.args.historyExposureScale, MAX_TAA_COLOR));

            history = fromYCoCg(clipToBox(toYCoCg(history), mean, deviation * CLIP_DEVIATIONS));
            color = lerp(color, max(history, 0.0f), HISTORY_WEIGHT);
        }
    }

    g_Output[pixel] = float4(min(decompress(color), MAX_TAA_COLOR), objectSpeed);
}
