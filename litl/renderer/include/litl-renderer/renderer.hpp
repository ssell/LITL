#ifndef LITL_RENDERER_H__
#define LITL_RENDERER_H__

#include <span>
#include <string>
#include <string_view>

#include "litl-core/api.hpp"
#include "litl-core/assert.hpp"
#include "litl-renderer/constants.hpp"
#include "litl-renderer/result.hpp"
#include "litl-renderer/rendererConfiguration.hpp"
#include "litl-renderer/frameData.hpp"
#include "litl-renderer/gpuTimestampScopes.hpp"
#include "litl-renderer/resources.hpp"
#include "litl-renderer/commands.hpp"
#include "litl-renderer/scopedBufferUpload.hpp"
#include "litl-renderer/resources/pipelineResource.hpp"

namespace litl
{
    /// <summary>
    /// Explicitly not defined in litl-renderer, but instead is defined in the implementation (litl-renderer-vulkan, etc.)
    /// </summary>
    struct RendererContext;
    struct ShaderReflection;

    struct SwapChainDimensions
    {
        uint32_t width = 1u;
        uint32_t height = 1u;
        float aspectRatio = 1.0f;
    };

    struct RendererOps
    {
        // renderer life-cycle
        bool (*build)(RendererContext*);
        void (*destroy)(RendererContext*);

        // resource life-cycle
        BufferHandle (*createBuffer)(RendererContext*, BufferDescriptor const&);
        void (*destroyBuffer)(RendererContext*, BufferHandle, bool);
        CommandBufferHandle (*createCommandBuffer)(RendererContext*, CommandBufferDescriptor const&);
        void (*destroyCommandBuffer)(RendererContext*, CommandBufferHandle);
        ComputePipelineHandle (*createComputePipeline)(RendererContext*, ComputePipelineDescriptor const&);
        void (*destroyComputePipeline)(RendererContext*, ComputePipelineHandle);
        GraphicsPipelineHandle (*createGraphicsPipeline)(RendererContext*, GraphicsPipelineDescriptor const&);
        void (*destroyGraphicsPipeline)(RendererContext*, GraphicsPipelineHandle);
        SamplerHandle (*createSampler)(RendererContext*, SamplerDescriptor const&);
        void (*destroySampler)(RendererContext*, SamplerHandle);
        ShaderModuleHandle (*createShaderModule)(RendererContext*, ShaderModuleDescriptor const&);
        ShaderModuleHandle (*getShaderModule)(RendererContext*, std::string const&);
        ShaderReflection* (*getShaderReflection)(RendererContext*, ShaderModuleHandle);
        void (*reloadShaderModule)(RendererContext*, ShaderModuleDescriptor const&);
        void (*destroyShaderModule)(RendererContext*, ShaderModuleHandle);
        TextureResourceHandle (*createTexture)(RendererContext*, TextureResourceDescriptor const&);
        void (*destroyTexture)(RendererContext*, TextureResourceHandle);

        // generic commands
        CommandBufferHandle (*cmdBeginFrame)(RendererContext*);
        bool (*cmdBegin)(RendererContext*, CommandBufferHandle);
        bool (*cmdEnd)(RendererContext*, CommandBufferHandle);
        bool (*cmdBeginRender)(RendererContext*, CommandBufferHandle, BeginRenderCommand const&);
        void (*cmdEndRender)(RendererContext*, CommandBufferHandle);
        void (*cmdPipelineBarrier)(RendererContext*, CommandBufferHandle, PipelineBarrierCommand const&);
        void (*cmdPipelineBarriers)(RendererContext*, CommandBufferHandle, std::span<PipelineBarrierCommand const>);
        void (*cmdBufferBarrier)(RendererContext*, CommandBufferHandle, BufferBarrierCommand const&);
        void (*cmdClearImage)(RendererContext*, CommandBufferHandle, ClearImageCommand const&);
        void (*cmdSetViewportAndScissor)(RendererContext*, CommandBufferHandle, SetViewportAndScissorCommand const&);
        void (*cmdBindGraphicsPipeline)(RendererContext*, CommandBufferHandle, GraphicsPipelineHandle);
        void (*cmdBindComputePipeline)(RendererContext*, CommandBufferHandle, ComputePipelineHandle);
        RendererResult (*cmdPushConstants)(RendererContext*, CommandBufferHandle, ShaderStage, std::span<std::byte const>, PipelineBindType);
        void (*cmdDraw)(RendererContext*, CommandBufferHandle, uint32_t, uint32_t, uint32_t, uint32_t);
        void (*cmdDrawIndexed)(RendererContext*, CommandBufferHandle, uint32_t, uint32_t, uint32_t, int32_t, uint32_t);
        void (*cmdSetDepthBias)(RendererContext*, CommandBufferHandle, float, float, float);
        void (*cmdDispatch)(RendererContext*, CommandBufferHandle, uint32_t, uint32_t, uint32_t);
        void (*cmdBeginGpuScope)(RendererContext*, CommandBufferHandle, std::string_view);
        void (*cmdEndGpuScope)(RendererContext*, CommandBufferHandle);

        // buffer commands and operations
        RendererResult (*cmdBindVertexBuffer)(RendererContext*, CommandBufferHandle, BufferHandle, uint64_t, uint32_t);
        RendererResult (*cmdBindVertexBuffers)(RendererContext*, CommandBufferHandle, BufferHandle*, uint64_t*, uint32_t, uint32_t);
        RendererResult (*cmdBindIndexBuffer)(RendererContext*, CommandBufferHandle, BufferHandle, IndexType);
        RendererResult (*cmdBindBuffer)(RendererContext*, CommandBufferHandle, BufferHandle, StringId, uint64_t, uint64_t, PipelineBindType);
        RendererResult (*cmdBufferUpload)(RendererContext*, CommandBufferHandle, std::span<std::byte const>, BufferHandle, uint64_t, uint64_t);
        RendererResult (*cmdBufferFlush)(RendererContext*, CommandBufferHandle);
        RendererResult (*mapBuffer)(RendererContext*, BufferHandle, MappedBuffer&);
        RendererResult (*unmapBuffer)(RendererContext*, BufferHandle);
        std::optional<uint64_t> (*getBufferDeviceAddress)(RendererContext*, BufferHandle);

        // texture commands and operations
        RendererResult (*cmdBindTexture)(RendererContext*, CommandBufferHandle, TextureResourceHandle, StringId, TextureBindingView, PipelineBindType);
        RendererResult (*cmdBindSampler)(RendererContext*, CommandBufferHandle, SamplerHandle, StringId, PipelineBindType);
        RendererResult (*cmdTextureUpload)(RendererContext*, CommandBufferHandle, std::span<std::byte const>, std::span<TextureUploadRegion const>, TextureResourceHandle);
        RendererResult (*mapTexture)(RendererContext*, TextureResourceHandle, MappedTexture&);
        RendererResult (*unmapTexture)(RendererContext*, TextureResourceHandle);
        uint32_t (*getTextureTableIndex)(RendererContext*, TextureResourceHandle);

        // pipeline commands and operations
        ShaderStage (*getGraphicsPipelinePushConstantStages)(RendererContext*, GraphicsPipelineHandle);

        // drawing
        bool (*beginRender)(RendererContext*, uint32_t);
        void (*submitCommands)(RendererContext*, std::span<CommandBufferHandle const>);
        RendererResult (*submitCommandsAndWait)(RendererContext*, std::span<CommandBufferHandle const>);
        void (*endRender)(RendererContext*);

        // misc
        DataFormat (*getSwapchainImageFormat)(RendererContext*);
        DataFormat (*getSwapchainDepthFormat)(RendererContext*);
        SwapChainDimensions (*getSwapchainDimensions)(RendererContext*);
        FrameData (*getFrameData)(RendererContext*);
        GpuTimings (*getGpuTimings)(RendererContext*);
        uint32_t (*getMaxPushConstantSize)(RendererContext*);
        void (*halt)(RendererContext*);
    };

    /// <summary>
    /// 
    /// </summary>
    class Renderer final
    {
    public:

        Renderer() = default;       // Provided only for initial service injection.
        Renderer(RendererOps const* ops, RendererContext* context);
        ~Renderer();

        Renderer(Renderer const&) = delete;
        Renderer& operator=(Renderer const&) = delete;

        // ---------------------------------------------------------------------------------
        // Renderer Life-Cycle
        // ---------------------------------------------------------------------------------

        bool build();
        void destroy();

        // ---------------------------------------------------------------------------------
        // Resource Life-Cycle
        // ---------------------------------------------------------------------------------

        /// <summary>
        /// 
        /// </summary>
        /// <param name="descriptor"></param>
        [[nodiscard]] BufferHandle createBuffer(BufferDescriptor const& descriptor) const noexcept;
        
        /// <summary>
        /// Destroys the underlying buffer resource pointed to by the provided handle.
        /// The buffer can either be destroyed immediately or deferred.
        /// </summary>
        void destroyBuffer(BufferHandle handle, bool immediate) const noexcept;
        
        /// <summary>
        /// 
        /// </summary>
        /// <param name="descriptor"></param>
        [[nodiscard]] CommandBufferHandle createCommandBuffer(CommandBufferDescriptor const& descriptor) const noexcept;
        
        /// <summary>
        /// Creates a transient scoped command buffer that submits its commands and cleans up the command buffer when it leaves scope.
        /// The transient buffer submits via submitCommandsAndWait and thus blocks until the commands have processed.
        /// </summary>
        [[nodiscard]] ScopedCommandBuffer createScopedCommandBuffer() const noexcept;

        /// <summary>
        /// Destroys the underlying command buffer resource pointed to by the provided handle.
        /// </summary>
        /// <param name="handle"></param>
        void destroyCommandBuffer(CommandBufferHandle handle) const noexcept;
        
        /// <summary>
        /// Destroys the underlying compute pipeline resource pointed to by the provided handle.
        /// </summary>
        /// <param name="descriptor"></param>
        [[nodiscard]] LITL_API ComputePipelineHandle createComputePipeline(ComputePipelineDescriptor const& descriptor) const noexcept;
        
        /// <summary>
        /// 
        /// </summary>
        /// <param name="handle"></param>
        LITL_API void destroyComputePipeline(ComputePipelineHandle handle) const noexcept;
        
        /// <summary>
        /// 
        /// </summary>
        /// <param name="descriptor"></param>
        [[nodiscard]] LITL_API GraphicsPipelineHandle createGraphicsPipeline(GraphicsPipelineDescriptor const& descriptor) const noexcept;
        
        /// <summary>
        /// Destroys the underlying graphics pipeline resource pointed to by the provided handle.
        /// </summary>
        /// <param name="handle"></param>
        LITL_API void destroyGraphicsPipeline(GraphicsPipelineHandle handle) const noexcept;
        
        /// <summary>
        /// 
        /// </summary>
        /// <param name="descriptor"></param>
        [[nodiscard]] SamplerHandle createSampler(SamplerDescriptor const& descriptor) const noexcept;
        
        /// <summary>
        /// Destroys the underlying sampler resource pointed to by the provided handle.
        /// </summary>
        /// <param name="handle"></param>
        void destroySampler(SamplerHandle handle) const noexcept;
        
        /// <summary>
        /// 
        /// </summary>
        /// <param name="descriptor"></param>
        [[nodiscard]] ShaderModuleHandle createShaderModule(ShaderModuleDescriptor const& descriptor) const noexcept;
        
        /// <summary>
        /// 
        /// </summary>
        /// <param name="resource"></param>
        [[nodiscard]] LITL_API ShaderModuleHandle getShaderModule(std::string const& resource) const noexcept;
        
        /// <summary>
        /// Retrieves the reflected shader structure. May return null if no matching reflection datais found.
        /// </summary>
        [[nodiscard]] LITL_API ShaderReflection* getShaderReflection(ShaderModuleHandle handle) const noexcept;

        /// <summary>
        /// 
        /// </summary>
        /// <param name="descriptor"></param>
        void reloadShaderModule(ShaderModuleDescriptor const& descriptor) const noexcept;
        
        /// <summary>
        /// Destroys the underlying shader resource pointed to by the provided handle.
        /// </summary>
        /// <param name="handle"></param>
        void destroyShaderModule(ShaderModuleHandle handle) const noexcept;
        
        /// <summary>
        /// 
        /// </summary>
        /// <param name="descriptor"></param>
        [[nodiscard]] TextureResourceHandle createTexture(TextureResourceDescriptor const& descriptor) const noexcept;
        
        /// <summary>
        /// Destroys the underlying texture resource pointed to by the provided handle.
        /// </summary>
        /// <param name="handle"></param>
        void destroyTexture(TextureResourceHandle handle) const noexcept;

        // ---------------------------------------------------------------------------------
        // Commands
        // ---------------------------------------------------------------------------------

        /// <summary>
        /// Retrieves the command buffer for the current frame and instructs it to start recording commands.
        /// </summary>
        CommandBufferHandle cmdBeginFrame() const noexcept;
        
        /// <summary>
        /// Instructs the provided command buffer to start recording commands.
        /// </summary>
        /// <param name="handle"></param>
        bool cmdBegin(CommandBufferHandle handle) const noexcept;
        
        /// <summary>
        /// Instructs the provided command buffer to stop recording commands.
        /// </summary>
        /// <param name="handle"></param>
        bool cmdEnd(CommandBufferHandle handle) const noexcept;
        
        /// <summary>
        /// Issues a command to begin a dynamic render pass.
        /// </summary>
        [[nodiscard]] LITL_API bool cmdBeginRender(CommandBufferHandle handle, BeginRenderCommand const& command) const noexcept;
        
        /// <summary>
        /// Issues a command to end a dynamic render pass.
        /// </summary>
        LITL_API void cmdEndRender(CommandBufferHandle handle) const noexcept;
        
        /// <summary>
        /// Issues a command that inserts both an execution dependency and a memory dependency.
        /// Effectively tells the driver that:
        /// 
        ///     "Before you do Y, make sure X has finished and make sure the results of X are visible."
        /// </summary>
        LITL_API void cmdPipelineBarrier(CommandBufferHandle handle, PipelineBarrierCommand const& command) const noexcept;

        /// <summary>
        /// Issues multiple pipeline barrier commands.
        /// </summary>
        LITL_API void cmdPipelineBarriers(CommandBufferHandle handle, std::span<PipelineBarrierCommand const> commands) const noexcept;

        /// <summary>
        /// Issues a barrier for a buffer that is written by the GPU. See BufferBarrierCommand.
        /// </summary>
        LITL_API void cmdBufferBarrier(CommandBufferHandle handle, BufferBarrierCommand const& command) const noexcept;
        
        /// <summary>
        /// Issues a command to clear the specified image/texture.
        /// </summary>
        LITL_API void cmdClearImage(CommandBufferHandle handle, ClearImageCommand const& command) const noexcept;
        
        /// <summary>
        /// Dynamically sets the viewport and scissor regions being rendered into.
        /// </summary>
        LITL_API void cmdSetViewportAndScissor(CommandBufferHandle handle, SetViewportAndScissorCommand const& command) const noexcept;
        
        /// <summary>
        /// Binds the specified graphics pipeline.
        /// </summary>
        LITL_API void cmdBindGraphicsPipeline(CommandBufferHandle handle, GraphicsPipelineHandle graphicsPipelineHandle) const noexcept;

        /// <summary>
        /// Binds the specified compute pipeline.
        /// </summary>
        LITL_API void cmdBindComputePipeline(CommandBufferHandle handle, ComputePipelineHandle computePipelineHandle) const noexcept;
        
        /// <summary>
        /// Submits the push constant data to the specified shader stage(s).
        /// Push constants are a small buffer of data typically limited to 128 or 256 bytes.
        /// 
        /// Note: a valid pipeline must first be bound for the given bind type. The values are pushed with that pipeline's layout.
        /// </summary>
        LITL_API RendererResult cmdPushConstants(CommandBufferHandle handle, ShaderStage shaderStage, std::span<std::byte const> data, PipelineBindType bindType) const noexcept;
        
        /// <summary>
        /// Issues a command to draw primitives.
        /// </summary>
        LITL_API void cmdDraw(CommandBufferHandle commandBuffer, uint32_t vertexCount, uint32_t instanceCount, uint32_t firstVertex, uint32_t firstInstance) const noexcept;

        /// <summary>
        /// Issues a command to draw indexed primitives.
        /// </summary>
        LITL_API void cmdDrawIndexed(CommandBufferHandle commandBuffer, uint32_t indexCount, uint32_t instanceCount, uint32_t firstIndex, int32_t vertexOffset, uint32_t firstInstance) const noexcept;
        
        /// <summary>
        /// Binds the vertex buffer as the current vertex input vertex source.
        /// </summary>
        LITL_API RendererResult cmdBindVertexBuffer(CommandBufferHandle commandBuffer, BufferHandle buffer, uint64_t offset = 0u, uint32_t firstBinding = 0u) const noexcept;
        
        /// <summary>
        /// Binds one or more vertex buffers as the current vertex input vertex source(s).
        /// </summary>
        LITL_API RendererResult cmdBindVertexBuffers(CommandBufferHandle commandBuffer, BufferHandle* buffers, uint64_t* offsets, uint32_t count, uint32_t firstBinding = 0u) const noexcept;
        
        /// <summary>
        /// Binds the index buffer as the current vertex input index source.
        /// </summary>
        LITL_API RendererResult cmdBindIndexBuffer(CommandBufferHandle commandBuffer, BufferHandle buffer, IndexType indexType = IndexType::Uint32) const noexcept;
        
        /// <summary>
        /// Binds a generic buffer to the specified slot.
        /// There must be an active graphics pipeline already bound prior to calling this command.
        /// </summary>
        LITL_API RendererResult cmdBindBuffer(CommandBufferHandle handle, BufferHandle buffer, StringId key, uint64_t offset, uint64_t range, PipelineBindType bindType) const noexcept;
        
        /// <summary>
        /// Binds the buffer to the currently bound graphics or compute pipeline.
        /// </summary>
        LITL_API RendererResult cmdBindBuffer(CommandBufferHandle handle, BufferHandle buffer, StringId key, PipelineBindType bindType) const noexcept;
        
        /// <summary>
        /// Utility for ensuring that a flush is called following buffer uploads.
        /// When the returned ScopedBufferUpload goes out of scope it automatically calls cmdBufferFlush.
        /// </summary>
        ScopedBufferUpload cmdBeginBufferUpload(CommandBufferHandle commandBuffer) const noexcept;
        
        /// <summary>
        /// Writes the provided data to the buffer.
        /// If necessary, a temporary staging buffer is employed to transfer the data to the GPU.
        /// Must call cmdBufferFlush after all uploads commands have been written if a ScopedBufferUpload (cmdBeginBfuferUpload) is not being used.
        /// </summary>
        /// <param name="commandBuffer"></param>
        /// <param name="source"></param>
        /// <param name="destBufferHandle"></param>
        /// <param name="sourceOffset"></param>
        /// <param name="destOffset"></param>
        LITL_API RendererResult cmdBufferUpload(CommandBufferHandle commandBuffer, std::span<std::byte const> source, BufferHandle destBufferHandle, uint64_t sourceOffset = 0ull, uint64_t destOffset = 0ull) const noexcept;
        
        /// <summary>
        /// Ensures that all buffer uploads are complete.
        /// </summary>
        /// <param name="commandBuffer"></param>
        LITL_API RendererResult cmdBufferFlush(CommandBufferHandle commandBuffer) const noexcept;
        
        /// <summary>
        /// Maps the memory address of the buffer so that it can be written to.
        /// </summary>
        /// <param name="buffer"></param>
        /// <param name="mapped"></param>
        RendererResult mapBuffer(BufferHandle buffer, MappedBuffer& mapped) const noexcept;
        
        /// <summary>
        /// Unmaps the buffer memory address to conclude any writes.
        /// </summary>
        /// <param name="buffer"></param>
        RendererResult unmapBuffer(BufferHandle buffer) const noexcept;

        /// <summary>
        /// If the buffer was created with the BufferDeviceAddress flag, this will return the 64-bit address.
        /// </summary>
        /// <param name="buffer"></param>
        [[nodiscard]] LITL_API std::optional<uint64_t> getBufferDeviceAddress(BufferHandle buffer) const noexcept;

        /// <summary>
        /// Binds the texture to the currently bound graphics or compute pipeline.
        /// </summary>
        LITL_API RendererResult cmdBindTexture(CommandBufferHandle commandBuffer, TextureResourceHandle texture, StringId textureId, TextureBindingView view, PipelineBindType bindType) const noexcept;

        /// <summary>
        /// Binds the sampler to the currently bound graphics or compute pipeline.
        /// </summary>
        LITL_API RendererResult cmdBindSampler(CommandBufferHandle commandBuffer, SamplerHandle sampler, StringId samplerId, PipelineBindType bindType) const noexcept;

        /// <summary>
        /// Writes the provided data to the texture's mipmap level 0 and array layer index 0.
        /// If necessary, a temporary staging texture is employed to transfer the data to the GPU.
        /// </summary>
        LITL_API RendererResult cmdTextureUpload(CommandBufferHandle commandBuffer, std::span<std::byte const> source, TextureResourceHandle destTextureHandle) const noexcept;

        /// <summary>
        /// Writes the provided data to the texture.
        /// If necessary, a temporary staging texture is employed to transfer the data to the GPU.
        /// </summary>
        LITL_API RendererResult cmdTextureUpload(CommandBufferHandle commandBuffer, std::span<std::byte const> source, std::span<TextureUploadRegion const> regions, TextureResourceHandle destTextureHandle) const noexcept;
        
        /// <summary>
        /// Maps the memory address of the texture so that it can be written to.
        /// </summary>
        /// <param name="texture"></param>
        /// <param name="mapped"></param>
        RendererResult mapTexture(TextureResourceHandle texture, MappedTexture& mapped);
        
        /// <summary>
        /// Unmaps the texture memory address to conclude any writes.
        /// </summary>
        /// <param name="texture"></param>
        RendererResult unmapTexture(TextureResourceHandle texture);

        /// <summary>
        /// Returns the index into the texture table that the texture resides in.
        /// If the texture is not in the texture table then returns the uint32_t null index.
        /// </summary>
        [[nodiscard]] LITL_API uint32_t getTextureTableIndex(TextureResourceHandle texture) const noexcept;

        /// <summary>
        /// Sets the active depth bias factors.
        /// </summary>
        LITL_API void cmdSetDepthBias(CommandBufferHandle commandBuffer, float constantFactor, float biasClamp, float biasSlope) const noexcept;

        /// <summary>
        /// Dispatch compute work items.
        /// </summary>
        LITL_API void cmdDispatch(CommandBufferHandle commandBuffer, uint32_t groupCountX, uint32_t groupCountY, uint32_t groupCountZ) const noexcept;

        /// <summary>
        /// Opens a named GPU timestamp scope. Scopes nest, and each must be closed by cmdEndGpuScope in the same frame.
        /// The name must outlive the renderer (use a string literal). Only recorded on the frame command buffer (cmdBeginFrame); ignored otherwise.
        /// Results arrive framesInFlight frames later through getGpuTimings.
        /// </summary>
        LITL_API void cmdBeginGpuScope(CommandBufferHandle commandBuffer, std::string_view name) const noexcept;

        /// <summary>
        /// Closes the innermost open GPU timestamp scope.
        /// </summary>
        LITL_API void cmdEndGpuScope(CommandBufferHandle commandBuffer) const noexcept;

        // ---------------------------------------------------------------------------------
        // Drawing
        // ---------------------------------------------------------------------------------

        /// <summary>
        /// Checks if the previous frame is done rendering and if we can begin rendering the next frame.
        /// </summary>
        /// <param name="maxWaitMs">If 0, then there will be no waiting for the frame to be ready.</param>
        [[nodiscard]] bool beginRender(uint32_t maxWaitMs) const noexcept;

        /// <summary>
        /// Submits the provided command buffer commands.
        /// </summary>
        /// <param name="commands"></param>
        void submitCommands(CommandBufferHandle commands) const noexcept;

        /// <summary>
        /// Submits all commands from the provided command buffers.
        /// The commands are synced with the current frame. To submit a transient intraframe command buffer, see submitCommandsAndWait.
        /// </summary>
        /// <param name="commands"></param>
        void submitCommands(std::span<CommandBufferHandle const> commands) const noexcept;

        /// <summary>
        /// Submits all commands from the provided command buffers.
        /// The commands are waited on and can be considered complete when this function returns.
        /// </summary>
        /// <param name="commands"></param>
        RendererResult submitCommandsAndWait(CommandBufferHandle commands) const noexcept;

        /// <summary>
        /// Submits all commands from the provided command buffers.
        /// The commands are waited on and can be considered complete when this function returns.
        /// </summary>
        /// <param name="command"></param>
        RendererResult submitCommandsAndWait(std::span<CommandBufferHandle const> command) const noexcept;

        /// <summary>
        /// Swaps and presents the rendered image. This effectively ends the current frame (as far as the renderer is concerned).
        /// </summary>
        void endRender() const noexcept;

        // ---------------------------------------------------------------------------------
        // Misc
        // ---------------------------------------------------------------------------------

        /// <summary>
        /// Returns the format of the swapchain color target.
        /// </summary>
        [[nodiscard]] LITL_API DataFormat getSwapchainImageFormat() const noexcept;

        /// <summary>
        /// Returns the format of the swapchain depth target.
        /// </summary>
        [[nodiscard]] LITL_API DataFormat getSwapchainDepthFormat() const noexcept;

        /// <summary>
        /// Retrieves the swap chain width and height and aspect ratio.
        /// </summary>
        [[nodiscard]] LITL_API SwapChainDimensions getSwapchainDimensions() const noexcept;
        
        /// <summary>
        /// Returns information about the current frame such as count and index.
        /// </summary>
        [[nodiscard]] LITL_API FrameData getFrameData() const noexcept;

        /// <summary>
        /// Returns the GPU timestamp scopes of the most recent frame whose results are available (framesInFlight frames ago).
        /// The span is valid until the next beginRender. Empty if timestamps are unsupported or disabled (RendererConfiguration::maxGpuTimestampScopes == 0).
        /// </summary>
        [[nodiscard]] LITL_API GpuTimings getGpuTimings() const noexcept;

        /// <summary>
        /// Returns the shader stages that use push constants for the specified graphics pipeline.
        /// </summary>
        /// <param name="handle"></param>
        [[nodiscard]] LITL_API ShaderStage getGraphicsPipelinePushConstantStages(GraphicsPipelineHandle handle) const noexcept;

        /// <summary>
        /// Forces a blocking wait until all GPU rendering operations are halted.
        /// </summary>
        void halt() const noexcept;

    private:

        [[nodiscard]] bool valid() const noexcept;

        RendererOps const* m_pOps;
        RendererContext* m_pContext;
        uint32_t m_maxPushConstantSize = 128u;
    };
}

#endif