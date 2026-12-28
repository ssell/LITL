// -----------------------------------------------------------------------------------------
// [lighting.slang]
// Lighting specific module. Containts light structures, functions, etc.
// -----------------------------------------------------------------------------------------

module lighting;
import common;
import textures;
import clusters;

__exported import brdf;

// -----------------------------------------------------------------------------------------
// Shadows
// -----------------------------------------------------------------------------------------

// Must match constants::MaxShadowCascades
public static const uint MAX_SHADOW_CASCADES = 4;

// Must match CascadeBlendFraction in ShadowManager
static const float CASCADE_BLEND_FRACTION = 0.1f;       // 10% of the cascade's depth range

// Point lights do not get any brighter than they are at 1 cm, so that surfaces right next to them do not divide by zero.
static const float MIN_LIGHT_DISTANCE_SQUARED = 0.0001f;

// Must match PointShadowNearPlane and PointShadowBorderTexels in pointShadows.hpp
static const float POINT_SHADOW_NEAR_PLANE = 0.05f;
static const float POINT_SHADOW_BORDER_TEXELS = 4.0f;

// Moves surfaces towards the light by this fraction of their distance. Where light arrives head-on, the slope bias and the normal offset are both zero,
// and rounding errors alone would make a surface shadow itself.
static const float POINT_SHADOW_RECEIVER_BIAS = 0.001f;

// Must match ShadowRenderViewData.hpp
public struct ShadowRenderViewData
{
    public float4x4 cascadeViewProj[MAX_SHADOW_CASCADES];
    public float4 cascadeSplits;
    public float4 cascadeNormalOffset;
    public float resolution;
    public float resolutionInverse;
    public uint shadowArrayIndex;
    public uint firstLayer;
    public uint cascadeCount;
    public uint lightIndex;
    public uint pointShadowArrayIndex;
    public float pointShadowResolution;
    public float pointShadowNormalOffset;
    public uint3 padding;
}

public struct ShadowInputs
{
    public ShadowRenderViewData* data;
    public float3 positionWS;
    public float3 geometricNormal;
    public float viewDepth;
};

public uint calcDirectionalLightShadowCascadeIndex(in ShadowInputs shadow)
{
    uint cidx = 0;

    // Select the first cadcade whose far split is beyond this fragment
    for (; cidx < shadow.data->cascadeCount; ++cidx)
    {
        if (shadow.viewDepth < shadow.data->cascadeSplits[cidx])
        {
            break;
        }
    }

    return cidx;
}

float sampleCascade(in ShadowRenderViewData* data, in ShadowInputs shadow, float3 L, uint cidx)
{
    // Normal offset. Push the lookup position along the geometric normal before projecting.
    // This removes most acne without inflating the depth bias. Scaling by (1 - NoL) keeps lit-facing surfaces tight
    // Note: the C++ side pre-scales the cascadeNormalOffset by world texel size.
    const float NoLg = saturate(dot(shadow.geometricNormal, L));
    const float3 posOffset = shadow.positionWS + shadow.geometricNormal * (shadow.data->cascadeNormalOffset[cidx] * (1.0f - NoLg));

    // Project into the light. The shadow view for directional is orthographic, so w == 1 and no divide is needed.
    // Additionally, the orthographic projection already negates [1][1] for our Vulkan backend, so NDC +y points down and lines up with texture v, so no flip needed.
    const float4 clip = mul(shadow.data->cascadeViewProj[cidx], float4(posOffset, 1.0f));
    const float2 uv = clip.xy * 0.5f + 0.5f;

    // reverse-Z: 1 = at the light's near plane, 0 = far. Outside of [0,1] needs no code: ClampBorder + OpaqueBlack returns "lit"
    const float ref = saturate(clip.z);
    const uint layer = shadow.data->firstLayer + cidx;

    return sampleGlobalShadowTextureArray5x5(
        shadow.data->shadowArrayIndex,
        uv,
        layer,
        ref,
        float2(shadow.data->resolution),
        float2(shadow.data->resolutionInverse));
}

/**
 * How much of the next cascade to blend in: 0 for most of the cascade, ramping to 1 across the last CASCADE_BLEND_FRACTION of its depth range.
 */
float calcCascadeBlend(float viewDepth, float cascadeStart, float cascadeEnd)
{
    const float band = (cascadeEnd - cascadeStart) * CASCADE_BLEND_FRACTION;
    return (band > 0.0f) ? saturate((viewDepth - (cascadeEnd - band)) / band) : 0.0f;
}

float calcDirectionalLightShadow(in float3 L, in ShadowInputs shadow, uint lightIndex)
{
    if ((shadow.data == nullptr) || 
        (shadow.data->shadowArrayIndex == UINT32_NULL_INDEX) || 
        (shadow.data->lightIndex != lightIndex) || 
        (shadow.data->cascadeCount == 0))
    {
        return 1.0f;
    }

    ShadowRenderViewData* data = shadow.data;
    const uint count = data->cascadeCount;
    const uint cidx = calcDirectionalLightShadowCascadeIndex(shadow);

    // If the furthest cascade no blending can/needs to be done.
    if (cidx == count)
    {
        return 1.0f;
    }

    const float cascadeStart = (cidx == 0) ? 0.0f : data->cascadeSplits[cidx - 1];
    const float cascadeEnd = data->cascadeSplits[cidx];
    const float frac = calcCascadeBlend(shadow.viewDepth, cascadeStart, cascadeEnd);

    const float cascadeSampleA = sampleCascade(data, shadow, L, cidx);

    if (frac <= 0.0f)
    {
        return cascadeSampleA;
    }

    const float cascadeSampleB = ((cidx + 1) < count) ? sampleCascade(data, shadow, L, cidx + 1) : 1.0f;

    return lerp(cascadeSampleA, cascadeSampleB, frac);
}

// -----------------------------------------------------------------------------------------
// Lights
// -----------------------------------------------------------------------------------------

public struct DirectionalLight
{
    public float4 colorIntensity;                   // (color.r, color.g, color.b, intensity)
    public float3 toLight;                          // Normalized vector to the directional light.
    public uint shadowIndex;                        // Index to the shadowmap that corresponds to this directional light.
};

// Must match PointLightData in pointLight.hpp
public struct PointLight
{
    public float3 positionWS;
    public float range;                             // Distance at which the light has faded to nothing.
    public float3 colorIntensity;                   // color.rgb * intensity, in candela.
    public uint shadowIndex;                        // First of the six layers of its shadow. UINT32_NULL_INDEX if it has none.
};

// Must match LightData in lightData.hpp
public struct LightData
{
    public float4 ambient;                          // (color.r, color.g, color.b, unused)
    public DirectionalLight* directionalLights;     // Pointer to the directional light buffer.
    public uint directionalLightCount;              // Number of directional lights.
    public uint pointLightCount;                    // Number of point lights.
    public PointLight* pointLights;                 // Pointer to the point light buffer.
    public uint2 padding;
}

float3 shadeDirectionalLights(LightData *lightData, in SurfaceData surface, in BrdfParams brdf, in ShadowInputs shadow)
{
    float3 total = 0;

    for (uint i = 0; i < lightData->directionalLightCount; ++i)
    {
        const DirectionalLight light = lightData->directionalLights[i];
        const float3 L = light.toLight;
        const float NdotL = saturate(dot(surface.normal, L));
        const float3 radiance = light.colorIntensity.rgb * light.colorIntensity.a;

        float3 lighting = evaluateBRDF(surface, brdf, L, radiance);
        float shadow = calcDirectionalLightShadow(L, shadow, i);
        // ... todo multiply by per-light shadow/visibility factor ...

        total += lighting * shadow;
    }

    return total;
}

/**
 * How much of the intensity (candela) of a point light arrives at a distance, as illuminance (lux).
 * The inverse-square law never reaches zero, so a window fades it out smoothly towards the range of the light. It barely changes anything up to half the range.
 */
float calcPointLightAttenuation(float distanceSquared, float range)
{
    const float ratioSquared = distanceSquared / (range * range);
    const float window = saturate(1.0f - (ratioSquared * ratioSquared));

    return (window * window) / max(distanceSquared, MIN_LIGHT_DISTANCE_SQUARED);
}

/**
 * How much of a point light reaches a surface: 0 in shadow, 1 if lit. L is the direction to the light.
 * The faces are aligned to the world axes, so their matrices are not needed. Must match createPointShadowFace in pointShadows.cpp.
 */
float calcPointLightShadow(in PointLight light, in ShadowInputs shadow, float3 L)
{
    if ((light.shadowIndex == UINT32_NULL_INDEX) || (shadow.data == nullptr) || (shadow.data->pointShadowArrayIndex == UINT32_NULL_INDEX))
    {
        return 1.0f;
    }

    const float resolution = shadow.data->pointShadowResolution;
    const float tanHalfFov = resolution / (resolution - (2.0f * POINT_SHADOW_BORDER_TEXELS));

    // Normal offset, see sampleCascade. The faces are perspective views, so texels cover more of the world further away from the light.
    const float3 fromLight = shadow.positionWS - light.positionWS;
    const float3 distances = abs(fromLight);
    const float texelWorld = (2.0f * tanHalfFov * max(distances.x, max(distances.y, distances.z))) / resolution;
    const float NoLg = saturate(dot(shadow.geometricNormal, L));
    const float3 v = fromLight + (shadow.geometricNormal * (shadow.data->pointShadowNormalOffset * texelWorld * (1.0f - NoLg)));

    // The face is the one of the longest axis. Its right and up are those of a left-handed look-at.
    const float3 a = abs(v);
    uint face;
    float viewDepth;
    float2 viewXY;

    if ((a.x >= a.y) && (a.x >= a.z))
    {
        face = (v.x >= 0.0f) ? 0 : 1;
        viewDepth = a.x;
        viewXY = float2((v.x >= 0.0f) ? -v.z : v.z, v.y);
    }
    else if (a.y >= a.z)
    {
        face = (v.y >= 0.0f) ? 2 : 3;
        viewDepth = a.y;
        viewXY = float2((v.y >= 0.0f) ? -v.x : v.x, v.z);
    }
    else
    {
        face = (v.z >= 0.0f) ? 4 : 5;
        viewDepth = a.z;
        viewXY = float2((v.z >= 0.0f) ? v.x : -v.x, v.y);
    }

    const float near = min(POINT_SHADOW_NEAR_PLANE, light.range * 0.5f);
    const float2 ndc = float2(viewXY.x, -viewXY.y) / (max(viewDepth, near) * tanHalfFov);                       // Y points down in Vulkan
    const float biasedDepth = max(viewDepth * (1.0f - POINT_SHADOW_RECEIVER_BIAS), near);
    const float ref = saturate((near * (light.range - biasedDepth)) / (biasedDepth * (light.range - near)));    // Reverse-Z

    return sampleGlobalShadowTextureArray5x5(
        shadow.data->pointShadowArrayIndex,
        (ndc * 0.5f) + 0.5f,
        light.shadowIndex + face,
        ref,
        float2(resolution),
        float2(1.0f / resolution));
}

// The cluster that a surface is in. See getLightClusterInputs in input.slang.
public struct LightClusterInputs
{
    public uint* lights;                            // One bit per light, WORDS_PER_CLUSTER for each cluster. If null then every light is evaluated.
    public uint index;
};

float3 shadePointLight(in PointLight light, in SurfaceData surface, in BrdfParams brdf, in ShadowInputs shadow)
{
    const float3 toLight = light.positionWS - shadow.positionWS;
    const float distanceSquared = dot(toLight, toLight);

    if (distanceSquared >= (light.range * light.range))
    {
        return float3(0.0f);
    }

    const float3 L = toLight / sqrt(max(distanceSquared, MIN_LIGHT_DISTANCE_SQUARED));

    if (dot(surface.normal, L) <= 0.0f)
    {
        return float3(0.0f);                        // Faces away from the light, so there is no need to sample its shadow
    }

    return evaluateBRDF(surface, brdf, L, light.colorIntensity * calcPointLightAttenuation(distanceSquared, light.range)) * calcPointLightShadow(light, shadow, L);
}

float3 shadePointLights(LightData *lightData, in SurfaceData surface, in BrdfParams brdf, in ShadowInputs shadow, in LightClusterInputs cluster)
{
    float3 total = 0;

    const uint clusteredCount = (cluster.lights != nullptr) ? min(lightData->pointLightCount, MAX_CLUSTERED_LIGHTS) : 0;

    for (uint first = 0; first < clusteredCount; first += 32)
    {
        uint mask = cluster.lights[(cluster.index * WORDS_PER_CLUSTER) + (first / 32)];

        while (mask != 0)
        {
            const uint i = first + firstbitlow(mask);
            mask &= mask - 1;                       // Clears the lowest bit

            total += shadePointLight(lightData->pointLights[i], surface, brdf, shadow);
        }
    }

    // The lights that did not fit into the clusters, or all of them if there are none.
    for (uint i = clusteredCount; i < lightData->pointLightCount; ++i)
    {
        total += shadePointLight(lightData->pointLights[i], surface, brdf, shadow);
    }

    return total;
}

/**
 * The number of point lights that shadeLights evaluates for a surface in a cluster. For the debug view.
 */
public uint countPointLights(LightData *lightData, in LightClusterInputs cluster)
{
    const uint clusteredCount = (cluster.lights != nullptr) ? min(lightData->pointLightCount, MAX_CLUSTERED_LIGHTS) : 0;
    uint total = lightData->pointLightCount - clusteredCount;

    for (uint first = 0; first < clusteredCount; first += 32)
    {
        total += countbits(cluster.lights[(cluster.index * WORDS_PER_CLUSTER) + (first / 32)]);
    }

    return total;
}

public float3 shadeLights(LightData *lightData, in SurfaceData surface, in ShadowInputs shadow, in LightClusterInputs cluster)
{
    const BrdfParams brdf = prepareBRDF(surface);

    const float3 directionalLighting = shadeDirectionalLights(lightData, surface, brdf, shadow);
    const float3 pointLighting = shadePointLights(lightData, surface, brdf, shadow, cluster);
    // ... todo other light types ...

    return directionalLighting + pointLighting;
}

/**
 * Flat ambient lighting. Treats the ambient color as light arriving equally from every direction.
 *
 * Metals have no diffuse color, so without the specular term they are black wherever direct light does not reach.
 * This is a stand-in for image-based lighting: the tint of the reflection is right, but there is no environment to reflect,
 * so it ignores roughness and view angle.
 *
 * Occlusion only applies here, because it stands for how much of the surroundings a point can see. Direct light has its own shadows.
 */
public float3 shadeAmbient(LightData *lightData, in SurfaceData surface)
{
    const BrdfParams brdf = prepareBRDF(surface);

    const float3 diffuse  = brdf.diffuseColor * (1.0f - brdf.f0);       // Same energy split as evaluateBRDF: what is reflected does not enter the surface.
    const float3 specular = brdf.f0;

    return lightData->ambient.rgb * (diffuse + specular) * surface.occlusion;
}