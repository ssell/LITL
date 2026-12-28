// -----------------------------------------------------------------------------------------
// lit.slang
// Physically based surface with textures and lighting.
//
// There is one fragment entry point per rendering path. Both build the surface with buildSurface, so they always agree on it:
//     fragmentMain    - Forward. Shades the surface and writes scene color.
//     fragmentGBuffer - Deferred. Writes the surface to the G-buffer, to be shaded later. See Material::GBufferEntryPointName.
// -----------------------------------------------------------------------------------------

import litl.library;

struct MaterialProperties
{
    float4 tint;
    float4 emissiveColor;               // Linear. Only .rgb is used.
    uint baseColor;
    uint normalMap;
    uint occlusionMap;
    uint roughnessMap;
    uint metallicMap;
    uint emissiveMap;
    float normalFactor;
    float occlusionFactor;
    float roughnessFactor;
    float metallicFactor;
    float emissiveStrength;             // Luminance in nits (cd/m^2) of a fully white emissive.
    float alphaCutoff;
};

[[vk::push_constant]] ConstantBuffer<PushConstants<MaterialProperties>> _pc;

// -----------------------------------------------------------------------------------------
// Vertex Shader
// -----------------------------------------------------------------------------------------

struct VertexOutput
{
    float4 position : SV_Position;
    float3 normal;
    float4 tangent;
    float2 uv;
    float3 color;
    float3 positionWS;
    float3 previousPositionWS;          // Where this point of the object was in the previous frame
    nointerpolation uint materialSlot;
};

[shader("vertex")]
VertexOutput vertexMain(VertexInput input, uint globalInstanceId: SV_VulkanInstanceID, uint localInstanceId: SV_InstanceID)
{
    VertexOutput output = (VertexOutput)0;

    const float4x4 worldMatrix = _pc.getWorldMatrix(globalInstanceId);
    const float4x4 mvpMatrix = mul(_pc.getViewProjectionMatrix(), worldMatrix);
    const float3x3 m3 = (float3x3)worldMatrix;
    const float detS = sign(determinant(m3));

    output.position     = mul(mvpMatrix, float4(input.position.xyz, 1.0f));
    output.positionWS   = mul(worldMatrix, float4(input.position.xyz, 1.0f)).xyz;
    output.previousPositionWS = mul(_pc.getPreviousWorldMatrix(globalInstanceId), float4(input.position.xyz, 1.0f)).xyz;
    output.normal       = mul(cofactor(m3), input.normal) * detS;       // Fine only for uniform scaled objects. Non-uniform scaled will need to transform by the inverse-transpose of the world matrix.
    output.tangent.xyz  = mul(m3, input.tangent.xyz);
    output.tangent.w    = input.tangent.w * detS;                       // Mirroring flips the handiness
    output.uv           = input.uv;
    output.color        = float3(1.0f, 1.0f, 1.0f);
    output.materialSlot = _pc.getMaterialSlot(globalInstanceId);
    
    return output;
}

// -----------------------------------------------------------------------------------------
// Surface (shared by every fragment entry point)
// -----------------------------------------------------------------------------------------

float3 buildSurfaceNormal(in VertexOutput input, in MaterialProperties matProps, bool isFrontFace)
{
    // Rebuild the frame from the interpolated vectors
    float3 N = normalize(input.normal);

    if (dot(input.tangent.xyz, input.tangent.xyz) < EPSILON)
    {
        return (N * (isFrontFace ? 1.0f : -1.0f));
    }

    float3 T = normalize(input.tangent.xyz - N * dot(N, input.tangent.xyz));
    float3 B = cross(N, T) * (input.tangent.w < 0.0f ? -1.0f : 1.0f);

    // Decode the tangent-space normal
    float3 nTS = sampleGlobalTexture(matProps.normalMap, input.uv).xyz * 2.0f - 1.0f;
    nTS.xy *= matProps.normalFactor;
    nTS = normalize(nTS);

    // Tangent space -> world space
    float3 Nw = normalize((T * nTS.x) + (B * nTS.y) + (N * nTS.z));
    Nw *= (isFrontFace ? 1.0f : -1.0f);

    return Nw;
}

/**
 * Resolves the material at this fragment. Discards the fragment if it is cut out by alpha masking.
 */
SurfaceData buildSurface(in VertexOutput input, bool isFrontFace, out float alpha)
{
    const MaterialProperties matProps = _pc.getMaterial(input.materialSlot);
    const float4 baseColor = sampleGlobalTexture(matProps.baseColor, input.uv) * matProps.tint;

    if (LITL_SC_RENDER_MASKED && (baseColor.a < matProps.alphaCutoff))
    {
        discard;
    }

    SurfaceData surface;
    surface.normal    = buildSurfaceNormal(input, matProps, isFrontFace);
    surface.toView    = normalize(_pc.passData.cameraPosition.xyz - input.positionWS);
    surface.baseColor = baseColor.rgb;
    surface.occlusion = sampleGlobalTexture(matProps.occlusionMap, input.uv).r * matProps.occlusionFactor;
    surface.roughness = sampleGlobalTexture(matProps.roughnessMap, input.uv).r * matProps.roughnessFactor;
    surface.metallic  = sampleGlobalTexture(matProps.metallicMap, input.uv).r * matProps.metallicFactor;
    surface.emissive  = sampleGlobalTexture(matProps.emissiveMap, input.uv).rgb * matProps.emissiveColor.rgb * matProps.emissiveStrength;

    alpha = baseColor.a;

    return surface;
}

// -----------------------------------------------------------------------------------------
// Fragment Shader - Deferred
// -----------------------------------------------------------------------------------------

[shader("fragment")]
GBufferOutput fragmentGBuffer(VertexOutput input, bool isFrontFace: SV_IsFrontFace)
{
    float alpha;            // Only used for masking, which buildSurface already did. Blended materials are always forward.
    const SurfaceData surface = buildSurface(input, isFrontFace, alpha);
    const float2 velocity = calculateVelocity(input.positionWS, input.previousPositionWS, _pc.passData);

    return packGBuffer(surface, velocity, _pc.passData);
}

// -----------------------------------------------------------------------------------------
// Fragment Shader - Forward
// -----------------------------------------------------------------------------------------

struct FragmentOutput
{
    float4 color : SV_Target;
};

[shader("fragment")]
FragmentOutput fragmentMain(VertexOutput input, bool isFrontFace: SV_IsFrontFace)
{
    FragmentOutput output = (FragmentOutput)0;

    float alpha;
    const SurfaceData surface = buildSurface(input, isFrontFace, alpha);

    ShadowInputs shadowInput;
    shadowInput.data = _pc.passData.shadowData;
    shadowInput.positionWS = input.positionWS;
    shadowInput.geometricNormal = surface.normal;
    shadowInput.viewDepth = mul(_pc.passData->view, float4(input.positionWS, 1.0f)).z;      // LH: +z forward

    const LightClusterInputs cluster = getLightClusterInputs(input.position.xy * _pc.passData->invViewportSize, shadowInput.viewDepth, _pc.passData);

    const float3 lighting = shadeLights(_pc.lightData, surface, shadowInput, cluster);
    const float3 ambient  = shadeAmbient(_pc.lightData, surface);
    const float3 color    = lighting + ambient + surface.emissive;

    output.color = float4(applyExposure(color, _pc.passData), alpha);

    if (LITL_SC_RENDER_BLENDED_PREMULTIPLY)
    {
        output.color.rgb *= alpha;
    }

    return output;
}