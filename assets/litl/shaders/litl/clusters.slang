// -----------------------------------------------------------------------------------------
// [clusters.slang]
// The grid that the view frustum is divided into to find the lights that reach a pixel. Written by lightClusters.slang, read by lighting.slang.
// -----------------------------------------------------------------------------------------

module clusters;

// Must match LightClusters in litl-engine/lights/lightClusters.hpp
public static const uint CLUSTER_GRID_WIDTH = 16;
public static const uint CLUSTER_GRID_HEIGHT = 9;
public static const uint CLUSTER_GRID_DEPTH = 24;
public static const uint CLUSTER_COUNT = CLUSTER_GRID_WIDTH * CLUSTER_GRID_HEIGHT * CLUSTER_GRID_DEPTH;
public static const uint MAX_CLUSTERED_LIGHTS = 512;
public static const uint WORDS_PER_CLUSTER = MAX_CLUSTERED_LIGHTS / 32;

// The first slice covers everything up to CLUSTER_NEAR, and the last everything beyond CLUSTER_FAR.
// The ones in between grow with the distance, so that clusters are about as deep as they are wide.
static const float CLUSTER_NEAR = 0.5f;
static const float CLUSTER_FAR = 100.0f;
static const float CLUSTER_MIDDLE_SLICES = float(CLUSTER_GRID_DEPTH - 2);

// The functions below are mirrored in tests/src/litl-engine/lights/lightClusters_tests.cpp. Change both together.

/**
 * The slice that a view depth is in.
 */
public uint getClusterSlice(float viewDepth)
{
    if (viewDepth < CLUSTER_NEAR)
    {
        return 0;
    }

    const float slice = log2(viewDepth / CLUSTER_NEAR) * (CLUSTER_MIDDLE_SLICES / log2(CLUSTER_FAR / CLUSTER_NEAR));
    return min(1 + uint(slice), CLUSTER_GRID_DEPTH - 1);
}

/**
 * The view depth that a slice starts at. The last slice has no end.
 */
public float getClusterSliceStart(uint slice)
{
    return (slice == 0) ? 0.0f : CLUSTER_NEAR * pow(CLUSTER_FAR / CLUSTER_NEAR, float(slice - 1) / CLUSTER_MIDDLE_SLICES);
}

/**
 * The index of the cluster at a position on screen (UV of the render target) and view depth.
 */
public uint getClusterIndex(float2 uv, float viewDepth)
{
    const uint2 tiles = uint2(CLUSTER_GRID_WIDTH, CLUSTER_GRID_HEIGHT);
    const uint2 tile = min(uint2(saturate(uv) * float2(tiles)), tiles - 1);

    return (((getClusterSlice(viewDepth) * CLUSTER_GRID_HEIGHT) + tile.y) * CLUSTER_GRID_WIDTH) + tile.x;
}

/**
 * Inverse of getClusterIndex: the tile (x, y) and slice (z) of a cluster.
 */
public uint3 getClusterCell(uint index)
{
    return uint3(index % CLUSTER_GRID_WIDTH, (index / CLUSTER_GRID_WIDTH) % CLUSTER_GRID_HEIGHT, index / (CLUSTER_GRID_WIDTH * CLUSTER_GRID_HEIGHT));
}
