// -----------------------------------------------------------------------------------------
// [editorUi.slang]
// Used by the editor to draw its UI (ImGui) onto the swapchain. The engine itself does not use it.
// -----------------------------------------------------------------------------------------

import litl.library;

// Must match UiPushConstants defined in litl/editor/src/uiRenderer.cpp
struct UiPushConstants
{
    float2 scale;                   // Pixels to clip space
    uint textureIndex;              // Packed with the sampler
    uint convertToLinear;
};

[[vk::push_constant]] ConstantBuffer<UiPushConstants> _pc;

// -----------------------------------------------------------------------------------------
// Vertex Shader
// -----------------------------------------------------------------------------------------

// Matches ImDrawVert
struct UiVertexInput
{
    [[vk::location(0)]] float2 position : POSITION;         // Pixels
    [[vk::location(1)]] float2 uv : TEXCOORD0;
    [[vk::location(2)]] float4 color : COLOR0;              // sRGB
};

struct UiVertexOutput
{
    float4 position : SV_Position;
    float2 uv : UV;
    float4 color : COLOR;
};

[shader("vertex")]
UiVertexOutput vertexMain(UiVertexInput input)
{
    UiVertexOutput output = (UiVertexOutput)0;

    output.position = float4((input.position * _pc.scale) - 1.0f, 0.0f, 1.0f);
    output.uv = input.uv;
    output.color = input.color;

    return output;
}

// -----------------------------------------------------------------------------------------
// Fragment Shader
// -----------------------------------------------------------------------------------------

[shader("fragment")]
float4 fragmentMain(UiVertexOutput input) : SV_Target
{
    float4 color = input.color * sampleGlobalTexture(_pc.textureIndex, input.uv);

    // ImGui's colors are sRGB. An sRGB swapchain expects linear colors and converts them itself, which would be once too often.
    // Converted here and not per vertex, so that gradients also look as ImGui intends.
    if (_pc.convertToLinear == LITL_TRUE)
    {
        color.rgb = sRGBToLinear(color.rgb);
    }

    return color;
}
