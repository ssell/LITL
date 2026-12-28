#ifndef LITL_ENGINE_RENDER_TAA_H__
#define LITL_ENGINE_RENDER_TAA_H__

#include <cstdint>

#include "litl-core/math/types.hpp"

namespace litl
{
    /// <summary>
    /// The number of frames after which the jitter repeats.
    /// </summary>
    inline constexpr uint32_t TaaJitterSampleCount = 8u;

    /// <summary>
    /// Element of the Halton low-discrepancy sequence, on the range [0, 1). The index starts at 1, as element 0 is always 0.
    /// </summary>
    [[nodiscard]] float halton(uint32_t index, uint32_t base) noexcept;

    /// <summary>
    /// How far to shift the image this frame, in pixels on the range [-0.5, 0.5). +x is right and +y is down.
    /// </summary>
    [[nodiscard]] vec2 getTaaJitter(uint32_t frame) noexcept;

    /// <summary>
    /// Shifts everything drawn with the projection by a number of pixels. Works for perspective and orthographic projections.
    /// Only for matrices that are rasterized with (or that undo that, such as when reconstructing a position from depth). Culling and shadows must not see it.
    /// </summary>
    [[nodiscard]] mat4 jitterProjection(mat4 const& projection, vec2 jitterPixels, vec2 viewportSize) noexcept;

    /// <summary>
    /// Takes a clip-space position of the current frame to that of the same world-space position in the previous frame. Divide the result by its w.
    /// 
    /// Both matrices must be unjittered. A pixel then maps exactly onto itself while the camera is still, whereas
    /// any left over jitter would resample, and so blur, the history every frame.
    /// </summary>
    [[nodiscard]] mat4 getReprojectionMatrix(mat4 const& currentViewProj, mat4 const& previousViewProj) noexcept;

    /// <summary>
    /// Tracks which of a camera's two TAA history buffers is written this frame, and whether the other one can be used.
    /// </summary>
    class TaaHistory
    {
    public:

        /// <summary>
        /// Call once for each frame that the camera renders, before anything else. Swaps the buffers.
        /// </summary>
        /// <param name="frame">Has to go up by one every frame.</param>
        /// <param name="recreated">True if the contents of the buffers were lost, such as by a resize.</param>
        void beginFrame(uint32_t frame, bool recreated) noexcept;

        /// <summary>
        /// Call once the current buffer is written, with the (unjittered) matrix and exposure that its contents were rendered with.
        /// The next frame has no valid history without this, as then the buffer holds something older or nothing at all.
        /// </summary>
        void markWritten(mat4 const& viewProj, float exposure) noexcept;

        /// <summary>
        /// Makes the next frame start without history (a camera cut or teleport).
        /// </summary>
        void invalidate() noexcept;

        /// <summary>
        /// Which buffer is written this frame, 0 or 1. The other one is that of the previous frame.
        /// </summary>
        [[nodiscard]] uint8_t getCurrentIndex() const noexcept;

        /// <summary>
        /// True if the other buffer was written in the previous frame, and not invalidated since.
        /// </summary>
        [[nodiscard]] bool isPreviousValid() const noexcept;

        /// <summary>
        /// What the other buffer was rendered with. Only meaningful if it is valid.
        /// </summary>
        [[nodiscard]] mat4 const& getPreviousViewProj() const noexcept;
        [[nodiscard]] float getPreviousExposure() const noexcept;

    private:

        struct Contents
        {
            mat4 viewProj{ mat4::identity() };
            float exposure{ 1.0f };
            uint32_t frame{ 0u };
            bool written{ false };
        };

        Contents m_previous{};
        Contents m_current{};
        uint8_t m_currentIndex{ 0u };
    };
}

#endif
