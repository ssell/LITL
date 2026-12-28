#ifndef LITL_ENGINE_RENDER_CAMERA_TARGET_REGISTRY_H__
#define LITL_ENGINE_RENDER_CAMERA_TARGET_REGISTRY_H__

#include <array>
#include <cstdint>

#include "litl-engine/constants.hpp"
#include "litl-engine/objects/objectHandles.hpp"
#include "litl-engine/render/cameraTargets.hpp"
#include "litl-engine/render/taa.hpp"

namespace litl
{
    class ObjectPool;
    class ResourceStateTracker;

    /// <summary>
    /// Owns each camera's intermediate render targets (G-buffer, SSAO, bloom, TAA history, ...), keyed by CameraHandle.
    ///
    /// Per-frame usage (main thread, during Render):
    ///
    ///     acquire(camera, w, h, features, frame)     <-- For every camera view this frame. Creates, resizes, or drops targets to match.
    ///     releaseUnused(frame)                        <-- Releases cameras not acquired for graceFrames frames.
    ///
    /// Targets are engine Textures in the ObjectPool, registered in the ResourceStateTracker for their whole life. A resize keeps the
    /// Texture (and its texture table slot) but swaps its underlying resource, so the registry re-tracks the new resource.
    ///
    /// Destroying a target only queues its GPU resource for deferred destruction in the renderer, so there is no frames-in-flight
    /// delay here. The grace period only avoids churn (and lost TAA history) when a camera skips a few frames.
    ///
    /// The CameraTargets returned by acquire stay at the same address while their camera has targets, so RenderViews may point at them for the frame.
    /// </summary>
    class CameraTargetRegistry
    {
    public:

        static constexpr uint32_t DefaultGraceFrames = 60u;

        void setup(ObjectPool& objectPool, ResourceStateTracker& stateTracker, uint32_t graceFrames = DefaultGraceFrames) noexcept;

        /// <summary>
        /// Releases every camera's targets.
        /// </summary>
        void destroy() noexcept;

        /// <summary>
        /// Makes sure the camera owns exactly the targets its features need, at the given render texture size.
        /// Returns nullptr if the features need no targets (any existing targets are released) or if there is no room for another camera.
        /// Calling it more than once for the same camera in the same frame returns the same targets without changing them.
        /// </summary>
        [[nodiscard]] CameraTargets const* acquire(CameraHandle camera, uint32_t width, uint32_t height, CameraFeatureFlag features, uint32_t frame) noexcept;

        /// <summary>
        /// Releases the targets of every camera that has not been acquired within the last graceFrames frames.
        /// </summary>
        void releaseUnused(uint32_t frame) noexcept;

        /// <summary>
        /// Releases the camera's targets now. Call when the camera is destroyed.
        /// </summary>
        void release(CameraHandle camera) noexcept;

        /// <summary>
        /// Marks the camera's TAA history as unusable for its next acquire (a camera cut or teleport).
        /// </summary>
        void invalidateHistory(CameraHandle camera) noexcept;

        /// <summary>
        /// Tells that the camera's current history buffer was written this frame, and what it was rendered with. The history is only valid next frame if this is called.
        /// </summary>
        /// <param name="viewProj">Without jitter.</param>
        void markHistoryWritten(CameraHandle camera, mat4 const& viewProj, float exposure) noexcept;

        /// <summary>
        /// Returns the camera's targets as of its last acquire, or nullptr.
        /// </summary>
        [[nodiscard]] CameraTargets const* find(CameraHandle camera) const noexcept;

        /// <summary>
        /// Approximate GPU memory held by all camera targets. See estimateCameraTargetBytes.
        /// </summary>
        [[nodiscard]] uint64_t residentBytes() const noexcept;

        /// <summary>
        /// Number of cameras that currently own targets.
        /// </summary>
        [[nodiscard]] uint32_t activeCameraCount() const noexcept;

    private:

        struct Entry
        {
            CameraHandle camera{};
            CameraTargets targets{};
            uint32_t frameLastAcquired{ 0u };
            bool active{ false };
            TaaHistory history{};
        };

        [[nodiscard]] Entry* findEntry(CameraHandle camera) noexcept;
        [[nodiscard]] Entry const* findEntry(CameraHandle camera) const noexcept;
        [[nodiscard]] Entry* allocateEntry(CameraHandle camera) noexcept;

        /// <summary>
        /// Creates or resizes one target to match the entry's current size. Returns true if the target's contents are new (created, recreated, or resized).
        /// </summary>
        [[nodiscard]] bool ensureTarget(Entry& entry, CameraTargetId id) noexcept;

        void destroyTarget(Entry& entry, CameraTargetId id) noexcept;
        void releaseEntry(Entry& entry) noexcept;
        void updateHistory(Entry& entry, bool historyRecreated, uint32_t frame) noexcept;

        ObjectPool* m_pObjectPool{ nullptr };
        ResourceStateTracker* m_pStateTracker{ nullptr };
        std::array<Entry, constants::MaxSceneCameras> m_entries{};
        uint32_t m_graceFrames{ DefaultGraceFrames };
        uint32_t m_nameCounter{ 0u };
    };
}

#endif
