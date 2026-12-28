#include "litl-engine/render/taa.hpp"

namespace litl
{
    float halton(uint32_t index, uint32_t base) noexcept
    {
        if (base < 2u)
        {
            return 0.0f;
        }

        // Mirrors the digits of the index around the decimal point.
        const float inverseBase = 1.0f / static_cast<float>(base);
        float fraction = 1.0f;
        float result = 0.0f;

        while (index > 0u)
        {
            fraction *= inverseBase;
            result += fraction * static_cast<float>(index % base);
            index /= base;
        }

        return result;
    }

    vec2 getTaaJitter(uint32_t frame) noexcept
    {
        const uint32_t index = (frame % TaaJitterSampleCount) + 1u;
        return vec2{ halton(index, 2u) - 0.5f, halton(index, 3u) - 0.5f };
    }

    mat4 jitterProjection(mat4 const& projection, vec2 jitterPixels, vec2 viewportSize) noexcept
    {
        // NDC is two units wide, and y-down like pixels are. Translating in clip space also scales the offset by w, which the perspective divide then removes.
        const vec3 offset{ (2.0f * jitterPixels.x()) / viewportSize.x(), (2.0f * jitterPixels.y()) / viewportSize.y(), 0.0f };
        return mat4::translation(offset) * projection;
    }

    mat4 getReprojectionMatrix(mat4 const& currentViewProj, mat4 const& previousViewProj) noexcept
    {
        // Compares the exact values. operator== of mat4 has a tolerance, which would ignore slow camera movement.
        if (currentViewProj.data() == previousViewProj.data())
        {
            return mat4::identity();
        }

        // The near and far plane are far apart, so inverting with floats is not precise enough to stay well within a pixel.
        const glm::dmat4 current{ currentViewProj.data() };
        const glm::dmat4 previous{ previousViewProj.data() };

        return mat4{ glm::mat4{ previous * glm::inverse(current) } };
    }

    void TaaHistory::beginFrame(uint32_t frame, bool recreated) noexcept
    {
        m_previous = m_current;
        m_previous.written = m_current.written && !recreated && ((m_current.frame + 1u) == frame);

        m_current = Contents{ .frame = frame };
        m_currentIndex ^= 1u;
    }

    void TaaHistory::markWritten(mat4 const& viewProj, float exposure) noexcept
    {
        m_current.viewProj = viewProj;
        m_current.exposure = exposure;
        m_current.written = true;
    }

    void TaaHistory::invalidate() noexcept
    {
        m_current.written = false;
    }

    uint8_t TaaHistory::getCurrentIndex() const noexcept
    {
        return m_currentIndex;
    }

    bool TaaHistory::isPreviousValid() const noexcept
    {
        return m_previous.written;
    }

    mat4 const& TaaHistory::getPreviousViewProj() const noexcept
    {
        return m_previous.viewProj;
    }

    float TaaHistory::getPreviousExposure() const noexcept
    {
        return m_previous.exposure;
    }
}
