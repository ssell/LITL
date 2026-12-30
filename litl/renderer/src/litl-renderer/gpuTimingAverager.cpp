#include "litl-renderer/gpuTimingAverager.hpp"

#include <algorithm>

namespace litl
{
    GpuTimingAverager::GpuTimingAverager(float intervalSeconds) noexcept
        : m_intervalSeconds{ intervalSeconds }
    {

    }

    bool GpuTimingAverager::update(GpuTimings const& timings, float dt) noexcept
    {
        if (!timings.scopes.empty() && (timings.frameCount != m_lastFrameCount))
        {
            m_lastFrameCount = timings.frameCount;
            m_sampleFrames += 1u;

            accumulate(timings.scopes);
        }

        m_elapsedSeconds += dt;

        if ((m_elapsedSeconds < m_intervalSeconds) || (m_sampleFrames == 0u))
        {
            return false;
        }

        completeInterval();

        return true;
    }

    void GpuTimingAverager::accumulate(std::span<GpuScopeTiming const> scopes) noexcept
    {
        size_t next = 0u;       // Where a new scope belongs, so that one that starts to run mid-interval is not listed last

        for (const auto& scope : scopes)
        {
            auto entry = std::ranges::find_if(m_entries, [&scope](Entry const& e) { return (e.name == scope.name) && (e.depth == scope.depth); });

            if (entry == m_entries.end())
            {
                entry = m_entries.insert(m_entries.begin() + static_cast<std::ptrdiff_t>(next), Entry{ .name = scope.name, .depth = scope.depth });
            }

            entry->totalMilliseconds += scope.milliseconds;
            entry->highestMilliseconds = (std::max)(entry->highestMilliseconds, scope.milliseconds);
            entry->samples += 1u;

            next = static_cast<size_t>(entry - m_entries.begin()) + 1u;
        }
    }

    void GpuTimingAverager::completeInterval() noexcept
    {
        m_averages.clear();

        for (const auto& entry : m_entries)
        {
            m_averages.push_back(GpuScopeAverage{
                .name = entry.name,
                .depth = entry.depth,
                .averageMilliseconds = entry.totalMilliseconds / static_cast<double>(entry.samples),
                .highestMilliseconds = entry.highestMilliseconds
            });
        }

        m_averagedFrames = m_sampleFrames;

        m_entries.clear();
        m_sampleFrames = 0u;
        m_elapsedSeconds = 0.0f;
    }

    std::span<GpuScopeAverage const> GpuTimingAverager::getAverages() const noexcept
    {
        return m_averages;
    }

    uint32_t GpuTimingAverager::getFrameCount() const noexcept
    {
        return m_averagedFrames;
    }
}
