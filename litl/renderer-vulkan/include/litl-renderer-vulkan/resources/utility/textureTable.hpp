#ifndef LITL_RENDERER_VULKAN_TEXTURE_TABLE_H__
#define LITL_RENDERER_VULKAN_TEXTURE_TABLE_H__

#include <array>
#include <cstdint>
#include <vector>

#include "litl-renderer-vulkan/common.hpp"
#include "litl-renderer/constants.hpp"
#include "litl-renderer/frameBufferedSlotWrites.hpp"
#include "litl-renderer/resources/texture.hpp"

namespace litl::vulkan
{
    struct RendererContext;
    struct TextureResource;

    /// <summary>
    /// The global texture table used for bindless texture sampling. Manages three distinct texture arrays:
    ///
    ///     * g_Textures: 2D Textures bound at set 0, binding 0.
    ///     * g_TextureArrays: 2D Texture Arrays bound at set 0, binding 1.
    ///     * g_TextureCubeArrays: Cubemap Textures bound at set 0, binding 2.
    ///
    /// When acquiring a texture slot index, the index is distinct based on the underlying array that is
    /// appropriate for the texture type. This means there may be duplicate integer indices handed out by
    /// the texture table, but there is no overlap of indices within the same type. Example:
    ///
    ///     acquire(handle, false, false)   ->  0
    ///     acquire(handle, true, false)    ->  0
    ///     acquire(handle, false, true)    ->  0
    ///     acquire(handle, false, false)   ->  1
    ///     acquire(handle, false, false)   ->  2
    ///     acquire(handle, true, false)    ->  1
    ///
    /// The slot allocation (who owns which slot) is shared, but the GPU descriptor set is duplicated once per frame in flight.
    /// acquire, release, and update never write a descriptor directly. They queue the write for every set, and each set
    /// applies its pending writes in flush() at a point where the GPU is not reading it:
    ///
    ///     * At the start of the frame that uses the set, after that frame's fence wait.
    ///     * Just before the frame's command buffer is submitted (catches slots changed while the frame was being recorded).
    ///
    /// This way a slot can be rewritten (resize, release, reuse) while earlier frames still sample its old contents through their own sets.
    /// </summary>
    class TextureTable final
    {
    public:

        [[nodiscard]] bool build(RendererContext& context) noexcept;
        void destroy() noexcept;

        [[nodiscard]] uint32_t acquire(TextureResourceHandle handle, bool isArray, bool isCube) noexcept;
        [[nodiscard]] bool release(uint32_t slot, TextureResourceHandle handle, bool isArray, bool isCube) noexcept;
        [[nodiscard]] bool update(uint32_t slot, TextureResourceHandle handle, bool isArray, bool isCube) noexcept;

        /// <summary>
        /// Applies every pending slot write to the descriptor set of the given frame in flight.
        /// Only call this when that set is not in use by the GPU: after the frame's fence wait, or before its command buffer is submitted.
        /// </summary>
        void flush(uint32_t frameInFlightIndex) noexcept;

        /// <summary>
        /// Returns the descriptor set for the given frame in flight.
        /// </summary>
        [[nodiscard]] VkDescriptorSet getDescriptorSet(uint32_t frameInFlightIndex) const noexcept;
        [[nodiscard]] VkDescriptorSetLayout getDescriptorSetLayout() const noexcept;
        [[nodiscard]] VkPipelineLayout getPipelineLayout() const noexcept;

    private:

        enum class TextureSubTableType
        {
            Texture2D = 0u,
            Texture2DArray = 1u,
            Texture2DCubeArray = 2u,
            Count
        };

        struct TextureSubTable
        {
            std::vector<TextureResourceHandle> slotOwners;
            std::vector<uint32_t> freeSlots;
            FrameBufferedSlotWrites<TextureResourceHandle> pendingWrites;       // Per frame-in-flight writes not yet applied to that frame's set.
            uint32_t capacity{ 0u };
            uint32_t head{ 0u };
            uint32_t freeCount{ 0u };
            TextureResourceHandle fallbackHandle{};
        };

        [[nodiscard]] bool buildDescriptorPool() noexcept;
        [[nodiscard]] bool buildDescriptorSetLayout() noexcept;
        [[nodiscard]] bool buildDescriptorSets() noexcept;
        [[nodiscard]] bool buildPipelineLayout() noexcept;
        [[nodiscard]] bool queueWrite(TextureSubTableType type, uint32_t slot, TextureResourceHandle handle) noexcept;
        [[nodiscard]] TextureSubTableType getSubTableType(bool isArray, bool isCube) const noexcept;
        [[nodiscard]] TextureSubTable& getSubTable(TextureSubTableType type) noexcept;

        RendererContext* m_pContext{ nullptr };
        VkDescriptorPool m_vkDescriptorPool{ VK_NULL_HANDLE };
        VkDescriptorSetLayout m_vkDescriptorSetLayout{ VK_NULL_HANDLE };
        std::array<VkDescriptorSet, constants::MaxFramesInFlight> m_vkDescriptorSets{};
        uint32_t m_setCount{ 0u };
        VkPipelineLayout m_vkPipelineLayout{ VK_NULL_HANDLE };
        std::array<TextureSubTable, static_cast<size_t>(TextureSubTableType::Count)> m_subtables;

        // Flush scratch, kept to avoid per-frame allocations. Image infos must outlive the vkUpdateDescriptorSets call that references them.
        std::vector<VkDescriptorImageInfo> m_imageInfoScratch;
        std::vector<VkWriteDescriptorSet> m_writeScratch;
    };
}

#endif
