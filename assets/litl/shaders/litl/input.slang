// -----------------------------------------------------------------------------------------
// [library.slang]
// Common shader inputs including vertex input layout and push constants.
// -----------------------------------------------------------------------------------------

module input;

import common;
import lighting;
import clusters;

// -----------------------------------------------------------------------------------------
// Properties Input
// -----------------------------------------------------------------------------------------

// Maps to RenderPerFrameData in litl-engine/render/renderStructs.hpp
public struct PerFrameData
{
    public uint frame;
    public uint frameIndex;
    public float elapsedTime;
    public float deltaTime;
};

// Maps to RenderPerPassData in litl-engine/render/renderStructs.hpp
// With TAA, the projection is jittered, and with it every matrix that contains it except previousViewProjection. Those are what the depth buffer was drawn with.
public struct PerPassData
{
    public float4x4 view;
    public float4x4 projection;
    public float4x4 viewProjection;
    public float4x4 invView;
    public float4x4 invProjection;
    public float4x4 invViewProjection;
    public float4 cameraPosition;
    public float2 viewportSize;             // Pixels. The whole render target, not the camera viewport.
    public float2 invViewportSize;          // 1 / viewportSize
    public ShadowRenderViewData* shadowData;
    public float exposure;
    uint padding0;
    public float4x4 previousViewProjection;     // Never jittered. Equal to that of this frame (without jitter) if there is no history.
    public uint* lightClusters;                 // Light bits of every cluster, or null. See getLightClusterInputs.
    uint2 padding1;
};

// Maps to RenderDataMap in litl-engine/render/renderStructs.hpp
public struct RenderInstanceData
{
    public uint gpuIndex;
    public uint materialSlot;
};

// Maps to RenderPushConstants in litl-engine/render/renderStructs.hpp
public struct PushConstants<MatProps>
{
    public PerFrameData* frameData;
    public PerPassData* passData;
    public RenderInstanceData* instanceData;
    public float4x4* worldMatrices;
    public MatProps* materialProperties;
    public LightData* lightData;
    public float4x4* previousWorldMatrices;

    public uint getGpuIndex(in uint globalInstanceId)
    {
        return instanceData[globalInstanceId].gpuIndex;
    }

    public float4x4 getWorldMatrix(in uint globalInstanceId)
    {
        return worldMatrices[getGpuIndex(globalInstanceId)];
    }

    // That of the previous frame. Equal to getWorldMatrix if the entity did not move, is new, or was teleported.
    public float4x4 getPreviousWorldMatrix(in uint globalInstanceId)
    {
        return previousWorldMatrices[getGpuIndex(globalInstanceId)];
    }

    public float4x4 getViewMatrix()
    {
        return passData->view;
    }

    public float4x4 getProjectionMatrix()
    {
        return passData->projection;
    }

    public float4x4 getViewProjectionMatrix()
    {
        return passData->viewProjection;
    }

    public uint getMaterialSlot(in uint globalInstanceId)
    {
        return instanceData[globalInstanceId].materialSlot;
    }

    public MatProps getMaterial(in uint slot)
    {
        return materialProperties[slot];
    }
};

/**
 * What shadeLights needs to find the lights that reach a position. UV of the render target, see ShadowInputs for the view depth.
 */
public LightClusterInputs getLightClusterInputs(float2 uv, float viewDepth, PerPassData* passData)
{
    LightClusterInputs inputs;
    inputs.lights = passData->lightClusters;
    inputs.index = getClusterIndex(uv, viewDepth);

    return inputs;
}

// Every shader that writes lit scene color must pass its final linear color through this, because the tone map in composite.slang expects it to be exposed.
// Colors that do not depend on the lights in the scene, like those of unlit.slang, are left out: they are already on the range that the screen can show.
// Never apply it to alpha.
public float3 applyExposure(in float3 color, PerPassData* passData)
{
    return LITL_SC_SKIP_EXPOSURE ? color : (color * passData->exposure);
}

// -----------------------------------------------------------------------------------------
// Vertex Input
// -----------------------------------------------------------------------------------------

// Maps to Vertex in litl-core/math/geometry/vertex.hpp
public struct VertexInput
{
    public float3 position;
    public float2 uv;
    public float3 normal;
    public float4 tangent;
};