#ifndef LITL_RENDERER_COMMANDS_BUFFER_BARRIER_H__
#define LITL_RENDERER_COMMANDS_BUFFER_BARRIER_H__

#include "litl-renderer/enums.hpp"
#include "litl-renderer/resources/buffer.hpp"

namespace litl
{
    /// <summary>
    /// Inserts a buffer memory barrier (dependency) into a command buffer, for buffers that the GPU itself writes to.
    /// Data that is written by the CPU before the command buffer is submitted does not need one.
    /// 
    /// Works like PipelineBarrierCommand, but buffers have no layout. The source also includes work of previous frames on the same queue.
    /// </summary>
    struct BufferBarrierCommand
    {
        /// <summary>
        /// The buffer that the barrier is for, all of it.
        /// </summary>
        BufferHandle buffer{};

        /// <summary>
        /// The prior writes (made in sourceStage) that must be made available. Reads have nothing to flush, waiting for their stage is enough.
        /// Only the Shader* and Transfer* accesses make sense for a buffer.
        /// </summary>
        ImageAccessFlag sourceAccess = static_cast<ImageAccessFlag>(ImageAccessFlagBits::None);

        /// <summary>
        /// The upcoming accesses (made in destStage) that those writes must be made visible to.
        /// </summary>
        ImageAccessFlag destAccess = static_cast<ImageAccessFlag>(ImageAccessFlagBits::None);

        /// <summary>
        /// The pipeline stage(s) that must finish before the barrier completes.
        /// </summary>
        PipelineStageFlag sourceStage = static_cast<PipelineStageFlag>(PipelineStageFlagBits::None);

        /// <summary>
        /// The pipeline stage(s) that must not start until the barrier completes.
        /// </summary>
        PipelineStageFlag destStage = static_cast<PipelineStageFlag>(PipelineStageFlagBits::None);
    };
}

#endif
