// -----------------------------------------------------------------------------------------
// [deferredLighting.slang]
// Used by DeferredLightingPass to shade the G-buffer into the scene color.
// It uses the same lighting functions as the forward path (see fragmentMain in lit.slang), so both produce the same image.
// -----------------------------------------------------------------------------------------

import litl.library;
import litl.compute;

// Must match DeferredLightingArgs in deferredLightingPass.cpp
struct DeferredLightingArgs
{
    LightData* lightData;
    uint2 outputSize;               // Pixels. The whole render target, not the camera viewport.
    float4 clearColor;              // Written where there is no surface. Already exposed.
};

[[vk::push_constant]] ConstantBuffer<ComputePushConstants<DeferredLightingArgs>> _pc;

[[vk::binding(0, BindSetPerObject)]] Texture2D<float4> g_GBuffer0;
[[vk::binding(1, BindSetPerObject)]] Texture2D<float2> g_GBuffer1;
[[vk::binding(2, BindSetPerObject)]] Texture2D<float4> g_GBuffer2;
[[vk::binding(3, BindSetPerObject)]] Texture2D<float3> g_GBuffer3;
[[vk::binding(4, BindSetPerObject)]] Texture2D<float> g_Depth;
[[vk::binding(5, BindSetPerObject)]] RWTexture2D<float4> g_Output;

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
        g_Output[pixel] = _pc.args.clearColor;
        return;
    }

    const float3 positionWS = reconstructPositionWS(pixelToUV(pixel, _pc.passData), depth, _pc.passData);
    const float3 toView = normalize(_pc.passData.cameraPosition.xyz - positionWS);
    const SurfaceData surface = unpackGBuffer(g_GBuffer0.Load(texel), g_GBuffer1.Load(texel), g_GBuffer2.Load(texel), toView);

    ShadowInputs shadowInput;
    shadowInput.data = _pc.passData.shadowData;
    shadowInput.positionWS = positionWS;
    shadowInput.geometricNormal = surface.normal;
    shadowInput.viewDepth = reconstructViewDepth(depth, _pc.passData);

    const float3 lighting = shadeLights(_pc.args.lightData, surface, shadowInput);
    const float3 ambient  = shadeAmbient(_pc.args.lightData, surface);
    const float3 emissive = g_GBuffer3.Load(texel);         // Already exposed

    g_Output[pixel] = float4(applyExposure(lighting + ambient, _pc.passData) + emissive, 1.0f);
}
