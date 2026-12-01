// -----------------------------------------------------------------------------------------
// [compute.slang]
// Compute shader related utilties and input.
// -----------------------------------------------------------------------------------------

module compute;

import input;

// Maps to ComputePushConstants<T> in renderStructs.hpp
public struct ComputePushConstants<PassArgs>
{
    public PerFrameData* frameData;
    public PerPassData *passData;
    public PassArgs args;
};