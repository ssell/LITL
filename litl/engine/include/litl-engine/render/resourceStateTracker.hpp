#ifndef LITL_ENGINE_RENDER_RESOURCE_STATE_TRACKER_H__
#define LITL_ENGINE_RENDER_RESOURCE_STATE_TRACKER_H__

#include "litl-renderer/renderer.hpp"

namespace litl
{
    enum class RenderResourceAccess : uint8_t
    {
        Unknown = 0u,
        Sampled,                // ShaderReadOnly, ShaderSampledRead
        StorageRead,            // General, ShaderStorageRead
        StorageWrite,           // General, ShaderStorageWrite
        StorageReadWrite,       // General, both
        ColorAttachment,        // Color, ColorWrite (+ ColorRead when loading)
        DepthAttachment,        // DepthStencil, DSRead | DSWrite
        DepthReadOnly,          // DepthStencilReadOnly, DSRead
        Count
    };

    struct RenderPassResourceUse
    {
        TextureResourceHandle texture{};
        RenderResourceAccess access{};
        PipelineStageFlag stage{};

        uint32_t mipLevel{ 0u };
        uint32_t mipCount{ 1u };
        bool discard{ false };              // Contents not needed (fromLayout = Undefined)
    };

    /// <summary>
    /// Tracks the layout and last access of each tracked texture, per mip, and works out the pipeline barriers a pass needs before it touches them.
    ///
    /// Passes declare how they will use each texture (PassResourceUse). The tracker compares that with the state left by the last use and emits only 
    /// the barriers needed for layout transitions and read/write hazards. State carries over between frames, because all work is submitted on one queue in order.
    ///
    /// Only textures registered with track() are managed. Textures that are barriered manually (the swapchain, the shadow pool) must never be tracked, 
    /// or the tracked state will no longer match the GPU.
    /// </summary>
    class ResourceStateTracker
    {
    public:

        static constexpr uint32_t AllRemainingMips = ~0u;       // Same as VK_REMAINING_MIP_LEVELS
        static constexpr uint32_t MaxTrackedMips = 14u;         // Enough mips for a 4096x4096 image
        static constexpr uint32_t MaxUsesPerPass = 16u;

        /// <summary>
        /// Starts tracking a texture. 
        /// Call this once, right after the texture is created. Every mip starts in initialLayout with no previous access, 
        /// so its first use waits on nothing. Pass a layout other than Undefined only if the creation path has already transitioned the image.
        /// </summary>
        void track(TextureResourceHandle handle, uint32_t mipCount, ImageLayoutType initialLayout = ImageLayoutType::Undefined) noexcept;

        /// <summary>
        /// Stops tracking a texture. 
        /// Call this when the texture is queued for deferred destruction, not when it is finally freed, so a reused handle can never pick up stale state.
        /// </summary>
        void untrack(TextureResourceHandle handle) noexcept;

        /// <summary>
        /// Marks a texture's contents as invalid without untracking it (e.g. after a resize in place, or to invalidate TAA history).
        /// Every mip goes back to Undefined, so the next use discards. The last access stages and access are kept, 
        /// so that the next write still waits for earlier reads and writes to finish.
        /// </summary>
        void reset(TextureResourceHandle handle) noexcept;

        /// <summary>
        /// Returns true if the handle is currently tracked.
        /// </summary>
        [[nodiscard]] bool isTracked(TextureResourceHandle handle) const noexcept;

        /// <summary>
        /// Returns the tracked layout of one mip. Mostly used to assert that a TextureBindingView's layout matches what the tracker recorded. 
        /// Returns Undefined for untracked handles.
        /// </summary>
        [[nodiscard]] ImageLayoutType getLayout(TextureResourceHandle handle, uint32_t mip) const noexcept;

        /// <summary>
        /// Works out the barriers needed before a pass runs with the given uses, appends them to outBarriers, and updates the tracked state to match the uses.
        ///
        /// Duplicate uses of the same texture and mip range in one pass are merged first, and conflicting layouts assert. 
        /// A barrier is emitted when the layout changes, the previous access wrote, or this use writes. 
        /// Read-after-read in the same layout emits nothing and adds this pass's stages to the tracked ones. 
        /// Neighbouring mips with identical barriers are merged into one ranged barrier.
        ///
        /// pipelineType selects the default stage for uses that do not set one. The caller records the result with cmdPipelineBarriers. 
        /// Nothing is sent to the renderer from here.
        /// </summary>
        void require(PipelineBindType pipelineType, std::span<RenderPassResourceUse const> uses, std::vector<PipelineBarrierCommand>& outBarriers) noexcept;

    private:

        /// <summary>
        /// State of a tracked resource. For textures this is tracked by mip (for bloom, etc.) but not by layer.
        /// </summary>
        struct MipState
        {
            ImageLayoutType layout{ ImageLayoutType::Undefined };
            PipelineStageFlag stage{ PipelineStageFlag::None };         // Stages of the last resource access.
            ImageAccessFlag access{ ImageAccessFlag::None };            // Last access of the resource. Was it a write?
        };

        struct Entry
        {
            uint32_t mipCount;
            std::array<MipState, MaxTrackedMips> mips;
        };

        [[nodiscard]] Entry* findEntry(TextureResourceHandle handle) noexcept;

        std::unordered_map<TextureResourceHandle, Entry> m_entries;
    };
}

#endif