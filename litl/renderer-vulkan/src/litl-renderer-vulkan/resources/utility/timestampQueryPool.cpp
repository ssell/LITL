#include "litl-renderer-vulkan/resources/utility/timestampQueryPool.hpp"

#include "litl-core/logging/logging.hpp"
#include "litl-renderer-vulkan/rendererContext.hpp"

namespace litl::vulkan
{
    bool TimestampQueryPool::build(RendererContext& context, uint32_t maxScopes) noexcept
    {
        m_pContext = &context;
        m_nanosecondsPerTick = static_cast<double>(context.device.timestampPeriod);
        m_validBits = context.device.timestampValidBits;

        if ((m_validBits == 0u) || (maxScopes == 0u))
        {
            return true;        // Unsupported (or disabled): stay inert.
        }

        m_scopes.setup(maxScopes);

        const VkQueryPoolCreateInfo createInfo{
            .sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,
            .queryType = VK_QUERY_TYPE_TIMESTAMP,
            .queryCount = m_scopes.queryCapacity()
        };

        const VkResult result = vkCreateQueryPool(context.device.vkDevice, &createInfo, nullptr, &m_vkQueryPool);

        if (result != VK_SUCCESS)
        {
            logError("Failed to create Vulkan timestamp query pool with result ", result);
            m_vkQueryPool = VK_NULL_HANDLE;
            return false;
        }

        // Each query reads back as a (value, availability) pair.
        m_resultScratch.resize(static_cast<size_t>(m_scopes.queryCapacity()) * 2u);
        m_tickScratch.resize(m_scopes.queryCapacity());

        return true;
    }

    void TimestampQueryPool::destroy() noexcept
    {
        if ((m_pContext != nullptr) && (m_vkQueryPool != VK_NULL_HANDLE))
        {
            vkDestroyQueryPool(m_pContext->device.vkDevice, m_vkQueryPool, nullptr);
        }

        m_vkQueryPool = VK_NULL_HANDLE;
        m_scopes.clear();
        m_resetRecorded = false;
        m_submitted = false;
    }

    void TimestampQueryPool::cmdReset(VkCommandBuffer vkCommandBuffer) noexcept
    {
        if (!isEnabled())
        {
            return;
        }

        vkCmdResetQueryPool(vkCommandBuffer, m_vkQueryPool, 0u, m_scopes.queryCapacity());

        m_scopes.clear();
        m_resetRecorded = true;
        m_submitted = false;
    }

    void TimestampQueryPool::cmdBeginScope(VkCommandBuffer vkCommandBuffer, std::string_view name) noexcept
    {
        if (!isEnabled() || !m_resetRecorded)
        {
            return;     // Writing a query that was not reset first is invalid.
        }

        const auto query = m_scopes.begin(name);

        if (query.has_value())
        {
            vkCmdWriteTimestamp2(vkCommandBuffer, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, m_vkQueryPool, *query);
        }
    }

    void TimestampQueryPool::cmdEndScope(VkCommandBuffer vkCommandBuffer) noexcept
    {
        if (!isEnabled() || !m_resetRecorded)
        {
            return;
        }

        const auto query = m_scopes.end();

        if (query.has_value())
        {
            vkCmdWriteTimestamp2(vkCommandBuffer, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, m_vkQueryPool, *query);
        }
    }

    void TimestampQueryPool::markSubmitted(uint32_t frameCount) noexcept
    {
        if (!isEnabled() || !m_resetRecorded)
        {
            return;
        }

        if (m_scopes.openCount() != 0u)
        {
            logWarning("Frame submitted with ", m_scopes.openCount(), " GPU timestamp scope(s) still open. They will not be reported.");
        }

        if (m_scopes.droppedCount() != 0u)
        {
            logWarning(m_scopes.droppedCount(), " GPU timestamp scope(s) dropped this frame. Raise RendererConfiguration::maxGpuTimestampScopes.");
        }

        m_submittedFrameCount = frameCount;
        m_submitted = true;
        m_resetRecorded = false;        // The next frame must reset again before writing.
    }

    bool TimestampQueryPool::readBack(std::vector<GpuScopeTiming>& out, uint32_t& outFrameCount) noexcept
    {
        if (!isEnabled() || !m_submitted)
        {
            return false;
        }

        m_submitted = false;

        const uint32_t queryCount = m_scopes.queryCount();

        out.clear();
        outFrameCount = m_submittedFrameCount;

        if (queryCount == 0u)
        {
            return true;
        }

        constexpr VkDeviceSize Stride = sizeof(uint64_t) * 2u;

        // No WAIT bit: the slot's fence has signalled, so everything is either available or was never written (an unclosed scope).
        const VkResult result = vkGetQueryPoolResults(
            m_pContext->device.vkDevice,
            m_vkQueryPool,
            0u,
            queryCount,
            static_cast<size_t>(queryCount) * Stride,
            m_resultScratch.data(),
            Stride,
            VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WITH_AVAILABILITY_BIT);

        if ((result != VK_SUCCESS) && (result != VK_NOT_READY))
        {
            logError("Failed to read back GPU timestamps with result ", result);
            return false;
        }

        for (uint32_t query = 0u; query < queryCount; ++query)
        {
            const uint64_t value = m_resultScratch[(query * 2u) + 0u];
            const uint64_t available = m_resultScratch[(query * 2u) + 1u];

            m_tickScratch[query] = (available != 0ull) ? value : GpuTimestampScopes::UnavailableTimestamp;
        }

        m_scopes.resolve(std::span<uint64_t const>{ m_tickScratch.data(), queryCount }, m_nanosecondsPerTick, m_validBits, out);

        return true;
    }
}
