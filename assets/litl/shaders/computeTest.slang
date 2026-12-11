// Test compute shader for v0.5 development that tints the input/output texture red.

import litl.common;
import litl.compute;

struct TestComputeProperties
{
    uint2 outputSize;
};

[[vk::binding(0, BindSetPerObject)]] RWTexture2D<float4> g_Output;
[[vk::push_constant]] ConstantBuffer<ComputePushConstants<TestComputeProperties>> _pc;

[shader("compute")]
[numthreads(8, 8, 1)]
void computeMain(uint3 id: SV_DispatchThreadID)
{
    if (any(id.xy >= _pc.args.outputSize))
    {
        return;
    }

    const float4 color = g_Output[id.xy];
    g_Output[id.xy] = float4(color.rgb * float3(1.0f, 0.8f, 0.8f), color.a);
}