// -----------------------------------------------------------------------------------------
// [lightClusters.slang]
// Used by LightClusterPass to find the point lights that reach each cluster of a view. One invocation per cluster.
// -----------------------------------------------------------------------------------------

import litl.library;
import litl.compute;

// Stands in for the end of the last slice, which has none.
static const float LAST_SLICE_END = 1000000.0f;

// Must match LightClusterArgs in lightClusterPass.cpp
struct LightClusterArgs
{
    LightData* lightData;
};

[[vk::push_constant]] ConstantBuffer<ComputePushConstants<LightClusterArgs>> _pc;

struct Bounds
{
    float3 minimum;
    float3 maximum;
};

/**
 * View-space box around a cluster. Slightly larger than the cluster itself, which widens with the distance.
 */
Bounds getClusterBounds(uint3 cell)
{
    const float2 tileSize = 1.0f / float2(CLUSTER_GRID_WIDTH, CLUSTER_GRID_HEIGHT);
    const float start = getClusterSliceStart(cell.z);
    const float end = (cell.z == (CLUSTER_GRID_DEPTH - 1)) ? LAST_SLICE_END : getClusterSliceStart(cell.z + 1);

    Bounds bounds;
    bounds.minimum = float3(LAST_SLICE_END);
    bounds.maximum = float3(-LAST_SLICE_END);

    for (uint i = 0; i < 8; ++i)
    {
        const float2 uv = (float2(cell.xy) + float2(i & 1, (i >> 1) & 1)) * tileSize;
        const float3 corner = reconstructPositionFromViewDepth(uv, ((i >> 2) == 0) ? start : end, _pc.passData);

        bounds.minimum = min(bounds.minimum, corner);
        bounds.maximum = max(bounds.maximum, corner);
    }

    return bounds;
}

bool reachesBounds(in PointLight light, in Bounds bounds)
{
    const float3 center = mul(_pc.passData->view, float4(light.positionWS, 1.0f)).xyz;
    const float3 offset = center - clamp(center, bounds.minimum, bounds.maximum);

    return dot(offset, offset) <= (light.range * light.range);
}

[shader("compute")]
[numthreads(64, 1, 1)]
void computeMain(uint3 id: SV_DispatchThreadID)
{
    const uint cluster = id.x;

    if (cluster >= CLUSTER_COUNT)
    {
        return;
    }

    const Bounds bounds = getClusterBounds(getClusterCell(cluster));
    const uint lightCount = min(_pc.args.lightData->pointLightCount, MAX_CLUSTERED_LIGHTS);

    // Words past the last light are never read, so they are left as they are.
    for (uint first = 0; first < lightCount; first += 32)
    {
        const uint count = min(lightCount - first, 32);
        uint mask = 0;

        for (uint bit = 0; bit < count; ++bit)
        {
            if (reachesBounds(_pc.args.lightData->pointLights[first + bit], bounds))
            {
                mask |= (1u << bit);
            }
        }

        _pc.passData->lightClusters[(cluster * WORDS_PER_CLUSTER) + (first / 32)] = mask;
    }
}
