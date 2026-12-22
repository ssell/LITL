#ifndef LITL_RENDERER_VULKAN_TIMESTAMP_QUERY_POOL_H__
#define LITL_RENDERER_VULKAN_TIMESTAMP_QUERY_POOL_H__

#include <cstdint>
#include <string_view>
#include <vector>

#include "litl-renderer-vulkan/common.hpp"
#include "litl-renderer/gpuTimestampScopes.hpp"

namespace litl::vulkan
{
    struct RendererContext;

    /// <summary>
    /// GPU timestamp queries for one frame in flight.
    ///
    /// Per frame, on the frame's own command buffer:
    ///
    ///     cmdReset                    <-- cmdBeginFrame, before any scope. Resets every query in the pool.
    ///     cmdBeginScope / cmdEndScope <-- Any number of (nested) named scopes, up to the configured capacity.
    ///     markSubmitted               <-- submitCommands, when the frame's command buffer is submitted.
    ///
    /// Then, once the same slot comes around again and its fence has signalled (beginRender), readBack converts the
    /// results without waiting on the GPU. So the timings returned always belong to the frame framesInFlight frames ago.
    ///
    /// Timestamps are written at VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT: each is taken once all previously recorded work has
    /// finished, so a scope measures the work recorded inside it rather than overlapping with what came before.
    /// </summary>
    class TimestampQueryPool final
    {
    public:

        /// <summary>
        /// Creates the query pool. Returns true without creating anything if the device's graphics queue has no timestamp support,
        /// in which case every other call does nothing.
        /// </summary>
        [[nodiscard]] bool build(RendererContext& context, uint32_t maxScopes) noexcept;
        void destroy() noexcept;

        [[nodiscard]] bool isEnabled() const noexcept { return m_vkQueryPool != VK_NULL_HANDLE; }

        /// <summary>
        /// Records a reset of the whole pool. Must be recorded before any scope this frame, outside of a render pass.
        /// Also forgets the previous frame's scopes.
        /// </summary>
        void cmdReset(VkCommandBuffer vkCommandBuffer) noexcept;

        /// <summary>
        /// Opens a named scope. The name must outlive the renderer (use a string literal).
        /// </summary>
        void cmdBeginScope(VkCommandBuffer vkCommandBuffer, std::string_view name) noexcept;

        /// <summary>
        /// Closes the innermost open scope.
        /// </summary>
        void cmdEndScope(VkCommandBuffer vkCommandBuffer) noexcept;

        /// <summary>
        /// The command buffer holding this frame's queries was submitted as the given frame.
        /// </summary>
        void markSubmitted(uint32_t frameCount) noexcept;

        /// <summary>
        /// Reads back the results of the last submitted frame, if any, without waiting. Must only be called once the slot's fence has signalled.
        /// Returns false (leaving out untouched) if nothing was submitted since the last read back.
        /// </summary>
        [[nodiscard]] bool readBack(std::vector<GpuScopeTiming>& out, uint32_t& outFrameCount) noexcept;

    private:

        RendererContext* m_pContext{ nullptr };
        VkQueryPool m_vkQueryPool{ VK_NULL_HANDLE };
        GpuTimestampScopes m_scopes{};

        /// <summary>
        /// Raw query results: (value, availability) pairs as written by vkGetQueryPoolResults with WITH_AVAILABILITY.
        /// </summary>
        std::vector<uint64_t> m_resultScratch;

        /// <summary>
        /// Per-query tick values handed to GpuTimestampScopes::resolve.
        /// </summary>
        std::vector<uint64_t> m_tickScratch;

        double m_nanosecondsPerTick{ 1.0 };
        uint32_t m_validBits{ 64u };
        uint32_t m_submittedFrameCount{ 0u };
        bool m_resetRecorded{ false };
        bool m_submitted{ false };
    };
}

#endif
