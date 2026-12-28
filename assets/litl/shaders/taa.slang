// -----------------------------------------------------------------------------------------
// [taa.slang]
// Used by TaaPass to blend the scene color, which is jittered by less than a pixel each frame, with the result of the previous frame.
// Over several frames that averages many samples per pixel.
// -----------------------------------------------------------------------------------------

import litl.library;
import litl.compute;

static const float HISTORY_WEIGHT = 0.9f;           // The rest is the new frame. Higher is smoother, but takes longer to adapt.
static const float MAX_TAA_COLOR = 65000.0f;        // Just below the largest value that a 16-bit float can store

// Must match TaaArgs in taaPass.cpp
struct TaaArgs
{
    float4x4 reprojection;          // Clip space of this frame to that of the previous one, both without jitter
    uint2 outputSize;
    float historyExposureScale;     // The history was exposed for the previous frame
    uint historyValid;              // If LITL_FALSE then the contents of g_History are undefined
};

[[vk::push_constant]] ConstantBuffer<ComputePushConstants<TaaArgs>> _pc;

[[vk::binding(0, BindSetPerObject)]] Texture2D<float4> g_SceneColor;
[[vk::binding(1, BindSetPerObject)]] Texture2D<float> g_Depth;
[[vk::binding(2, BindSetPerObject)]] Texture2D<float4> g_History;
[[vk::binding(3, BindSetPerObject)]] RWTexture2D<float4> g_Output;

/**
 * Where the surface seen at uv was in the previous frame. Returns false if that was outside of the image.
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
        return false;       // Was behind the camera
    }

    previousUV = ((previous.xy / previous.w) + 1.0f) * 0.5f;
    return all(previousUV >= 0.0f) && all(previousUV <= 1.0f);
}

[shader("compute")]
[numthreads(8, 8, 1)]
void computeMain(uint3 id: SV_DispatchThreadID)
{
    if (any(id.xy >= _pc.args.outputSize))
    {
        return;
    }

    const float4 scene = g_SceneColor[id.xy];

    // An invalid value would otherwise stay in the history forever.
    float3 color = any(isnan(scene.rgb)) ? float3(0.0f) : clamp(scene.rgb, 0.0f, MAX_TAA_COLOR);

    if (_pc.args.historyValid == LITL_TRUE)
    {
        const float2 uv = (float2(id.xy) + 0.5f) / float2(_pc.args.outputSize);
        float2 previousUV;

        if (reproject(uv, g_Depth[id.xy], previousUV))
        {
            const float3 history = g_History.SampleLevel(getGlobalSampler(DefaultSamplerIndex_LinearClampNoMip), previousUV, 0.0f).rgb;
            color = lerp(color, min(history * _pc.args.historyExposureScale, MAX_TAA_COLOR), HISTORY_WEIGHT);
        }
    }

    g_Output[id.xy] = float4(color, scene.a);
}
