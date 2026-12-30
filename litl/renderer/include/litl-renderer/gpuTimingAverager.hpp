#ifndef LITL_RENDERER_GPU_TIMING_AVERAGER_H__
#define LITL_RENDERER_GPU_TIMING_AVERAGER_H__

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include "litl-core/api.hpp"
#include "litl-renderer/gpuTimestampScopes.hpp"

namespace litl
{
    /// <summary>
    /// The GPU time of one named scope over several frames.
    /// </summary>
    struct GpuScopeAverage
    {
        /// <summary>
        /// See GpuScopeTiming::name.
        /// </summary>
        std::string_view name{};

        /// <summary>
        /// See GpuScopeTiming::depth.
        /// </summary>
        uint32_t depth{ 0u };

        /// <summary>
        /// The average over the frames that had the scope, which may not be all of them.
        /// </summary>
        double averageMilliseconds{ 0.0 };

        double highestMilliseconds{ 0.0 };
    };

    /// <summary>
    /// Averages the timings of Renderer::getGpuTimings over an interval, as those of a single frame vary too much to read.
    /// </summary>
    class GpuTimingAverager
    {
    public:

        LITL_API explicit GpuTimingAverager(float intervalSeconds) noexcept;

        /// <summary>
        /// Adds the timings of a frame, unless they were already added. Call once per frame.
        /// Returns true if this completed an interval, and so there are new averages.
        /// </summary>
        LITL_API bool update(GpuTimings const& timings, float dt) noexcept;

        /// <summary>
        /// The averages of the last completed interval, in the order the scopes were opened. Empty until there is one.
        /// Valid until the next update.
        /// </summary>
        [[nodiscard]] LITL_API std::span<GpuScopeAverage const> getAverages() const noexcept;

        /// <summary>
        /// The number of frames that the averages are from.
        /// </summary>
        [[nodiscard]] LITL_API uint32_t getFrameCount() const noexcept;

    private:

        struct Entry
        {
            std::string_view name{};
            uint32_t depth{ 0u };
            double totalMilliseconds{ 0.0 };
            double highestMilliseconds{ 0.0 };
            uint32_t samples{ 0u };
        };

        void accumulate(std::span<GpuScopeTiming const> scopes) noexcept;
        void completeInterval() noexcept;

        std::vector<Entry> m_entries;                   // Of the current interval
        std::vector<GpuScopeAverage> m_averages;        // Of the last completed interval
        float m_intervalSeconds{ 0.0f };
        float m_elapsedSeconds{ 0.0f };
        uint32_t m_sampleFrames{ 0u };
        uint32_t m_averagedFrames{ 0u };
        uint32_t m_lastFrameCount{ ~0u };
    };
}

#endif
