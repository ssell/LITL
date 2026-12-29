// -----------------------------------------------------------------------------------------
// [composite.slang]
// Used by CompositePass to draw the final image of each camera onto the swapchain, as the last render step.
// It is inteded that this shader is used on its own and not as part of a Material.
// -----------------------------------------------------------------------------------------

import litl.library;
import litl.tonemapping;

static const uint CompositeModeColor = 0;
static const uint CompositeModeDepthFinite = 1;
static const uint CompositeModeDepthInfinite = 2;
static const uint CompositeModeDepthOrthographic = 3;

// Must match CompositePushConstants defined in compositePass.cpp
struct CompositePushConstants
{
    uint sourceTextureIndex;
    uint mode;
    float zNear;
    float zFar;
    uint tonemapper;
    uint convertSRGB;
    float vignetteIntensity;        // 0 = off
    float vignetteSmoothness;
    float2 vignetteScale;           // See getVignetteScale in postProcessSettings.hpp
    uint bloomTextureIndex;
    float bloomIntensity;           // 0 = off
};

[[vk::push_constant]] ConstantBuffer<CompositePushConstants> _pc;

// -----------------------------------------------------------------------------------------
// Vertex Shader (full-screen triangle)
// -----------------------------------------------------------------------------------------

struct VertexOutput
{
    float4 position : SV_Position;
    float2 uv : UV;
}

[shader("vertex")]
VertexOutput vertexMain(uint vertexId : SV_VertexID)
{
    VertexOutput output = (VertexOutput)0;

    output.uv = float2((vertexId << 1) & 2, vertexId & 2); // (0,0) (2,0) (0,2)
    output.position = float4((output.uv * 2.0f) - 1.0f, 0.0f, 1.0f);

    return output;
}

// -----------------------------------------------------------------------------------------
// Fragment Shader
// -----------------------------------------------------------------------------------------

float linearizeReverseZFinite(float depth, float near, float far)
{
    return (near * far) / (depth * (far - near) + near);
}

float linearizeReverseZInfinite(float depth, float near, float far)
{
    return (near / depth);
}

float linearizeReverseZOrthographic(float depth, float near, float far)
{
    return far - (depth * (far - near));
}

/**
 * What to multiply the tone mapped color with. 1 in the center, and 1 - intensity in the corners.
 */
float calculateVignette(float2 uv)
{
    const float distance = length(((uv * 2.0f) - 1.0f) * _pc.vignetteScale);        // 1 in the corners
    const float start = 1.0f - max(_pc.vignetteSmoothness, 0.001f);                 // smoothstep is undefined if both edges are the same

    return 1.0f - (_pc.vignetteIntensity * smoothstep(start, 1.0f, distance));
}

[shader("fragment")]
float4 fragmentMain(VertexOutput input) : SV_Target
{
    const float4 sampled = sampleGlobalTexture(_pc.sourceTextureIndex, input.uv);
    float4 color = sampled;

    if (_pc.mode == CompositeModeColor)
    {
        // Already exposed by the shaders that wrote it. See applyExposure in input.slang.
        if (_pc.bloomIntensity > 0.0f)
        {
            // A blend rather than a sum, so that bloom spreads light without adding any.
            color.rgb = lerp(color.rgb, sampleGlobalTexture(_pc.bloomTextureIndex, input.uv).rgb, _pc.bloomIntensity);
        }

        color.a = 1.0f;         // TAA stores something else in it
        color.rgb = applyTonemap(color.rgb, _pc.tonemapper);
        color.rgb *= calculateVignette(input.uv);

        if (_pc.convertSRGB == LITL_TRUE)
        {
            color.rgb = linearToSRGB(color.rgb);
        }
    }
    else
    {
        float viewZ = 0.0f;

        switch (_pc.mode)
        {
        case CompositeModeDepthFinite:
            viewZ = linearizeReverseZFinite(sampled.r, _pc.zNear, _pc.zFar);
            break;

        case CompositeModeDepthInfinite:
            viewZ = linearizeReverseZInfinite(sampled.r, _pc.zNear, _pc.zFar);
            break;

        case CompositeModeDepthOrthographic:
            viewZ = linearizeReverseZOrthographic(sampled.r, _pc.zNear, _pc.zFar);
            break;

        default:
            break;
        }

        const float t = 1.0f - saturate((viewZ - _pc.zNear) / (_pc.zFar - _pc.zNear)); // near = white, far = black
        color = float4(t.rrr, 1.0f);
    }

    return color;
}