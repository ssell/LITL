#ifndef LITL_RENDERER_GPU_TIMESTAMP_SCOPES_H__
#define LITL_RENDERER_GPU_TIMESTAMP_SCOPES_H__

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace litl
{
    /// <summary>
    /// The GPU time spent in one named scope of a frame.
    /// </summary>
    struct GpuScopeTiming
    {
        /// <summary>
        /// The name given when the scope was opened. Points at the caller's storage, which must outlive the renderer (use string literals).
        /// </summary>
        std::string_view name{};

        double milliseconds{ 0.0 };

        /// <summary>
        /// Nesting depth. 0 for an outermost scope, 1 for a scope opened inside it, and so on.
        /// </summary>
        uint32_t depth{ 0u };
    };

    /// <summary>
    /// The GPU timings of the most recent frame whose results have been read back.
    /// </summary>
    struct GpuTimings
    {
        /// <summary>
        /// The FrameData::frameCount the timings were recorded on. Lags the current frame by framesInFlight.
        /// </summary>
        uint32_t frameCount{ 0u };

        /// <summary>
        /// One entry per completed scope, in the order the scopes were opened. Valid until the next beginRender.
        /// </summary>
        std::span<GpuScopeTiming const> scopes{};
    };

    /// <summary>
    /// Backend-independent bookkeeping for one frame's timestamp scopes: which query index each scope begin and end writes,
    /// the nesting, and turning the raw tick values back into durations.
    ///
    /// Each scope owns two consecutive queries: 2 * scopeIndex (begin) and 2 * scopeIndex + 1 (end).
    /// Scopes past the capacity are dropped, but still balance their end() so nesting stays correct.
    /// </summary>
    class GpuTimestampScopes
    {
    public:

        static constexpr uint32_t QueriesPerScope = 2u;

        /// <summary>
        /// Marks a timestamp that the GPU has not (yet) written. resolve skips scopes that touch one.
        /// </summary>
        static constexpr uint64_t UnavailableTimestamp = ~0ull;

        void setup(uint32_t maxScopes) noexcept
        {
            m_maxScopes = maxScopes;
            m_scopes.clear();
            m_scopes.reserve(maxScopes);
            m_openStack.clear();
            m_openStack.reserve(maxScopes);
            m_droppedCount = 0u;
        }

        /// <summary>
        /// Forgets every scope, ready for a new frame. Keeps the capacity.
        /// </summary>
        void clear() noexcept
        {
            m_scopes.clear();
            m_openStack.clear();
            m_droppedCount = 0u;
        }

        /// <summary>
        /// Opens a scope. Returns the query index to write the begin timestamp to, or nullopt if the scope was dropped (capacity reached).
        /// </summary>
        [[nodiscard]] std::optional<uint32_t> begin(std::string_view name) noexcept
        {
            if (m_scopes.size() >= m_maxScopes)
            {
                m_openStack.push_back(DroppedScope);
                ++m_droppedCount;
                return std::nullopt;
            }

            const uint32_t scopeIndex = static_cast<uint32_t>(m_scopes.size());

            m_scopes.push_back(Scope{
                .name = name,
                .depth = static_cast<uint32_t>(m_openStack.size()),
                .closed = false
            });

            m_openStack.push_back(scopeIndex);

            return scopeIndex * QueriesPerScope;
        }

        /// <summary>
        /// Closes the innermost open scope. Returns the query index to write the end timestamp to,
        /// or nullopt if that scope was dropped or no scope is open.
        /// </summary>
        [[nodiscard]] std::optional<uint32_t> end() noexcept
        {
            if (m_openStack.empty())
            {
                return std::nullopt;
            }

            const uint32_t scopeIndex = m_openStack.back();
            m_openStack.pop_back();

            if (scopeIndex == DroppedScope)
            {
                return std::nullopt;
            }

            m_scopes[scopeIndex].closed = true;

            return (scopeIndex * QueriesPerScope) + 1u;
        }

        /// <summary>
        /// Converts the frame's raw timestamps (indexed by query) into durations, appended to out in begin order.
        /// Scopes that were never closed, or whose timestamps are unavailable, are skipped.
        /// </summary>
        /// <param name="timestamps">Raw tick values per query, UnavailableTimestamp where not written.</param>
        /// <param name="nanosecondsPerTick">VkPhysicalDeviceLimits::timestampPeriod.</param>
        /// <param name="validBits">VkQueueFamilyProperties::timestampValidBits. The tick difference is masked to this many bits, which handles wrap-around.</param>
        void resolve(std::span<uint64_t const> timestamps, double nanosecondsPerTick, uint32_t validBits, std::vector<GpuScopeTiming>& out) const noexcept
        {
            const uint64_t mask = (validBits >= 64u) ? ~0ull : ((1ull << validBits) - 1ull);

            for (uint32_t i = 0u; i < static_cast<uint32_t>(m_scopes.size()); ++i)
            {
                const Scope& scope = m_scopes[i];
                const uint32_t beginQuery = i * QueriesPerScope;
                const uint32_t endQuery = beginQuery + 1u;

                if (!scope.closed || (endQuery >= timestamps.size()))
                {
                    continue;
                }

                const uint64_t beginTicks = timestamps[beginQuery];
                const uint64_t endTicks = timestamps[endQuery];

                if ((beginTicks == UnavailableTimestamp) || (endTicks == UnavailableTimestamp))
                {
                    continue;
                }

                const uint64_t elapsedTicks = (endTicks - beginTicks) & mask;

                out.push_back(GpuScopeTiming{
                    .name = scope.name,
                    .milliseconds = (static_cast<double>(elapsedTicks) * nanosecondsPerTick) / 1'000'000.0,
                    .depth = scope.depth
                });
            }
        }

        /// <summary>
        /// Number of scopes recorded this frame (dropped scopes excluded).
        /// </summary>
        [[nodiscard]] uint32_t scopeCount() const noexcept { return static_cast<uint32_t>(m_scopes.size()); }

        /// <summary>
        /// Number of queries written this frame: the range that must be read back.
        /// </summary>
        [[nodiscard]] uint32_t queryCount() const noexcept { return scopeCount() * QueriesPerScope; }

        /// <summary>
        /// Number of queries the backend's pool must hold.
        /// </summary>
        [[nodiscard]] uint32_t queryCapacity() const noexcept { return m_maxScopes * QueriesPerScope; }

        [[nodiscard]] uint32_t maxScopes() const noexcept { return m_maxScopes; }
        [[nodiscard]] uint32_t openCount() const noexcept { return static_cast<uint32_t>(m_openStack.size()); }
        [[nodiscard]] uint32_t droppedCount() const noexcept { return m_droppedCount; }

    private:

        static constexpr uint32_t DroppedScope = ~0u;

        struct Scope
        {
            std::string_view name{};
            uint32_t depth{ 0u };
            bool closed{ false };
        };

        std::vector<Scope> m_scopes;
        std::vector<uint32_t> m_openStack;
        uint32_t m_maxScopes{ 0u };
        uint32_t m_droppedCount{ 0u };
    };
}

#endif
