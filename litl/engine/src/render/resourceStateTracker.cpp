#include "litl-engine/render/resourceStateTracker.hpp"
#include "litl-core/assert.hpp"

namespace litl
{
    namespace
    {
        // One use after merging every declaration of the same(texture, mip range) in a pass.
        struct ResolvedUse
        {
            TextureResourceHandle texture{};
            uint32_t mipLevel{ 0u };
            uint32_t mipCount{ 0u };
            ImageLayoutType layout{ ImageLayoutType::Undefined };
            ImageAccessFlag access{ ImageAccessFlagBits::None };
            PipelineStageFlag stage{ PipelineStageFlagBits::None };
            bool writes{ false };
            bool discard{ false };
        };

        struct AccessInfo
        {
            ImageLayoutType layout;
            ImageAccessFlag access;
            PipelineStageFlag graphicsStage;        // Default when PipelineBindType::Graphics
            PipelineStageFlag computeStage;         // Default when PipelineBindType::Compute
            bool writes;
        };

        static constexpr std::array<AccessInfo, static_cast<uint32_t>(PassResourceAccess::Count)> ResourceAccessInfoMap{
            AccessInfo{ .layout = ImageLayoutType::Undefined, .access = ImageAccessFlag::None, .graphicsStage = PipelineStageFlag::None, .computeStage = PipelineStageFlag::None, .writes = false },
            AccessInfo{ .layout = ImageLayoutType::ShaderReadOnly, .access = ImageAccessFlag::ShaderSampledRead, .graphicsStage = PipelineStageFlag::FragmentShader, .computeStage = PipelineStageFlag::ComputeShader, .writes = false },
            AccessInfo{ .layout = ImageLayoutType::General, .access = ImageAccessFlag::ShaderStorageRead, .graphicsStage = PipelineStageFlag::FragmentShader, .computeStage = PipelineStageFlag::ComputeShader, .writes = false },
            AccessInfo{ .layout = ImageLayoutType::General, .access = ImageAccessFlag::ShaderStorageWrite, .graphicsStage = PipelineStageFlag::FragmentShader, .computeStage = PipelineStageFlag::ComputeShader, .writes = true },
            AccessInfo{ .layout = ImageLayoutType::General, .access = ImageAccessFlag::ShaderStorageRead | ImageAccessFlag::ShaderStorageWrite, .graphicsStage = PipelineStageFlag::FragmentShader, .computeStage = PipelineStageFlag::ComputeShader, .writes = true },
            AccessInfo{ .layout = ImageLayoutType::Color, .access = ImageAccessFlag::ColorRead | ImageAccessFlag::ColorWrite, .graphicsStage = PipelineStageFlag::ColorAttachmentOutput, .computeStage = PipelineStageFlag::None, .writes = true },
            AccessInfo{ .layout = ImageLayoutType::DepthStencil, .access = ImageAccessFlag::DepthStencilRead | ImageAccessFlag::DepthStencilWrite, .graphicsStage = PipelineStageFlag::EarlyFragmentTests | PipelineStageFlag::LateFragmentTests, .computeStage = PipelineStageFlag::None, .writes = true },
            AccessInfo{ .layout = ImageLayoutType::DepthStencilReadOnly, .access = ImageAccessFlag::DepthStencilRead, .graphicsStage = PipelineStageFlag::EarlyFragmentTests | PipelineStageFlag::LateFragmentTests, .computeStage = PipelineStageFlag::None, .writes = false }
        };

        static_assert(ResourceAccessInfoMap.size() == static_cast<size_t>(PassResourceAccess::Count));

        constexpr ImageAccessFlag WriteAccessBits =
            ImageAccessFlagBits::ShaderWrite |
            ImageAccessFlagBits::ColorWrite |
            ImageAccessFlagBits::DepthStencilWrite |
            ImageAccessFlagBits::TransferWrite |
            ImageAccessFlagBits::HostWrite |
            ImageAccessFlagBits::MemoryWrite |
            ImageAccessFlagBits::ShaderStorageWrite;

        [[nodiscard]] constexpr bool any(ImageAccessFlag flags) noexcept
        {
            return static_cast<uint64_t>(flags) != 0ull;
        }

        [[nodiscard]] constexpr bool any(PipelineStageFlag flags) noexcept
        {
            return static_cast<uint64_t>(flags) != 0ull;
        }

        /**
         * Two layouts requested for the same subresource in one pass. Returns Undefined when they cannot coexist.
         */
        [[nodiscard]] constexpr ImageLayoutType mergeLayouts(ImageLayoutType a, ImageLayoutType b) noexcept
        {
            if (a == b)
            {
                return a;
            }

            // Sampling a depth image while depth testing read-only is legal in DepthStencilReadOnly.
            const bool sampledAndDepthRead =
                ((a == ImageLayoutType::ShaderReadOnly) && (b == ImageLayoutType::DepthStencilReadOnly)) ||
                ((b == ImageLayoutType::ShaderReadOnly) && (a == ImageLayoutType::DepthStencilReadOnly));

            return sampledAndDepthRead ? ImageLayoutType::DepthStencilReadOnly : ImageLayoutType::Undefined;
        }

        /**
         * True if two barriers differ only in their mip range, and b starts where a ends.
         */
        [[nodiscard]] bool canExtend(PipelineBarrierCommand const& a, PipelineBarrierCommand const& b) noexcept
        {
            return 
                (a.texture == b.texture) &&
                (a.fromLayout == b.fromLayout) &&
                (a.toLayout == b.toLayout) &&
                (a.sourceAccess == b.sourceAccess) &&
                (a.destAccess == b.destAccess) &&
                (a.sourceStage == b.sourceStage) &&
                (a.destStage == b.destStage) &&
                (a.layer == b.layer) &&
                (a.layerCount == b.layerCount) &&
                ((a.mipLevel + a.mipCount) == b.mipLevel);
        }
    }

    void ResourceStateTracker::track(TextureResourceHandle handle, uint32_t mipCount, ImageLayoutType initialLayout) noexcept
    {
        if (mipCount > MaxTrackedMips)
        {
            logError("ResourceStateTracker::track requested for a texture with ", mipCount, " mips, but only ", MaxTrackedMips, " are supported. The remaining mips will not be tracked.");
            mipCount = MaxTrackedMips;
        }

        // Tracking a handle again starts it over.
        Entry entry{};
        entry.mipCount = mipCount;

        for (uint32_t i = 0u; i < mipCount; ++i)
        {
            entry.mips[i].layout = initialLayout;
        }

        m_entries.insert_or_assign(handle, entry);
    }

    void ResourceStateTracker::untrack(TextureResourceHandle handle) noexcept
    {
        m_entries.erase(handle);
    }

    void ResourceStateTracker::reset(TextureResourceHandle handle) noexcept
    {
        Entry* entry = findEntry(handle);

        if (entry == nullptr)
        {
            return;
        }

        for (uint32_t mip = 0u; mip < entry->mipCount; ++mip)
        {
            // Make the contents meaningless so the next use transitions from Undefined.
            // The stage and access values are intentionally kept due to the potential for readers and writers to still be in flight.
            entry->mips[mip].layout = ImageLayoutType::Undefined;
        }
    }

    bool ResourceStateTracker::isTracked(TextureResourceHandle handle) const noexcept
    {
        return m_entries.find(handle) != m_entries.end();
    }

    ImageLayoutType ResourceStateTracker::getLayout(TextureResourceHandle handle, uint32_t mip) const noexcept
    {
        auto find = m_entries.find(handle);

        if (find == m_entries.end())
        {
            return ImageLayoutType::Undefined;
        }

        if (mip >= find->second.mipCount)
        {
            return ImageLayoutType::Undefined;
        }

        return find->second.mips[mip].layout;
    }

    ResourceStateTracker::Entry* ResourceStateTracker::findEntry(TextureResourceHandle handle) noexcept
    {
        auto find = m_entries.find(handle);

        if (find == m_entries.end())
        {
            return nullptr;
        }

        return &find->second;
    }

    void ResourceStateTracker::require(PipelineBindType pipelineType, std::span<PassResourceUse const> uses, std::vector<PipelineBarrierCommand>& outBarriers) noexcept
    {
        // ---------------------------------------------------------------------------------
        // Phase 1: Resolve each declared use and merge the duplicates within this pass.
        // ---------------------------------------------------------------------------------

        std::array<ResolvedUse, MaxUsesPerPass> resolved{};
        uint32_t resolvedCount{ 0u };

        for (const auto& use : uses)
        {
            Entry* entry = findEntry(use.texture);
            
            if (entry == nullptr)
            {
                logWarning("ResourceStateTracker::require requested for untracked texture.");
                continue;
            }

            const uint32_t mipCount = (use.mipCount == AllRemainingMips) ? (entry->mipCount - use.mipLevel) : use.mipCount;

            if ((mipCount == 0u) || ((use.mipLevel + mipCount) > entry->mipCount))
            {
                logWarning("ResourceStateTracker::require requested for out-of-bounds mip range.");
                continue;
            }

            const AccessInfo& info = ResourceAccessInfoMap[static_cast<uint32_t>(use.access)];
            PipelineStageFlag stage = use.stage;

            if (!any(stage))
            {
                stage = (pipelineType == PipelineBindType::Graphics) ? info.graphicsStage : info.computeStage;
            }

            if (!any(stage))
            {
                logWarning("ResourceStateTracker::require requested for access kind that is not valid for pass type.");
                continue;
            }

            // Look for an earlier use of the same texture in this pass.
            ResolvedUse* existing = nullptr;

            for (uint32_t i = 0u; i < resolvedCount; ++i)
            {
                ResolvedUse& other = resolved[i];

                if (other.texture != use.texture)
                {
                    continue;
                }

                const bool sameRange = (other.mipLevel == use.mipLevel) && (other.mipCount == mipCount);
                const bool overlaps = (use.mipLevel < (other.mipLevel + other.mipCount)) && (other.mipLevel < (use.mipLevel + mipCount));

                if (sameRange)
                {
                    existing = &other;
                    break;
                }

                // Disjoint mip ranges are fine (bloom: read mip n-1, write mip n).
                // Partially overlapping ranges would need splitting, which no pass needs yet.
                LITL_ASSERT_MSG(!overlaps, "ResourceStateTracker::require: partially overlapping mip ranges in one pass. This is currently unsupported.", );
            }

            if (existing != nullptr)
            {
                const ImageLayoutType merged = mergeLayouts(existing->layout, info.layout);

                if (merged == ImageLayoutType::Undefined)
                {
                    logWarning("ResourceStateTracker::require: conflicting layouts for one subresource in one pass.");
                    continue;
                }

                existing->layout = merged;
                existing->access = existing->access | info.access;
                existing->stage = existing->stage | stage;
                existing->writes = existing->writes || info.writes;
                existing->discard = existing->discard && use.discard;       // Keep contents if any use needs them.
            }
            else
            {
                if (resolvedCount == MaxUsesPerPass)
                {
                    logWarning("ResourceStateTracker::require: too many uses in one pass.");
                    continue;
                }

                resolved[resolvedCount++] = ResolvedUse{
                    .texture = use.texture,
                    .mipLevel = use.mipLevel,
                    .mipCount = mipCount,
                    .layout = info.layout,
                    .access = info.access,
                    .stage = stage,
                    .writes = info.writes,
                    .discard = use.discard
                };
            }
        }

        // ---------------------------------------------------------------------------------
        // Phase 2: Compare with the tracked state per mip, emit and coalesce barriers.
        // ---------------------------------------------------------------------------------

        const size_t firstNewBarrier = outBarriers.size();          // Only coalesce barriers emitted by this specific call.

        for (uint32_t i = 0u; i < resolvedCount; ++i)
        {
            const auto& use = resolved[i];
            Entry* entry = findEntry(use.texture);                  // Known to exist due to phase 1

            for (uint32_t mip = use.mipLevel; mip < (use.mipLevel + use.mipCount); ++mip)
            {
                MipState& old = entry->mips[mip];

                const bool layoutChange = (old.layout != use.layout);
                const bool oldWrote = any(old.access & WriteAccessBits);
                const bool isReadAfterRead = !layoutChange && !oldWrote && !use.writes;

                // The barrier after a write only makes it visible to the stages and accesses of the first reader. If this reader adds
                // any, it needs a barrier of its own. The stages are None if there was no earlier use, and so nothing to wait on.
                const bool isAlreadyVisible = !any(old.stage) || (!any(use.stage & ~old.stage) && !any(use.access & ~old.access));

                if (isReadAfterRead && isAlreadyVisible)
                {
                    old.stage = old.stage | use.stage;
                    old.access = old.access | use.access;
                }
                else
                {
                    const PipelineBarrierCommand barrier{
                        .texture = use.texture,
                        .fromLayout = use.discard ? ImageLayoutType::Undefined : old.layout,
                        .toLayout = use.layout,
                        .sourceAccess = oldWrote ? (old.access & WriteAccessBits) : ImageAccessFlag{ ImageAccessFlagBits::None },
                        .destAccess = use.access,
                        .sourceStage = old.stage,           // None on first use, which is valid. For a read-after-read this chains onto the barrier of the earlier reader, which waited on the write.
                        .destStage = use.stage,
                        .layer = 0u,
                        .layerCount = 1u,                   // tracked textures are not layered
                        .mipLevel = mip,
                        .mipCount = 1u
                    };

                    if ((outBarriers.size() > firstNewBarrier) && canExtend(outBarriers.back(), barrier))
                    {
                        ++outBarriers.back().mipCount;
                    }
                    else
                    {
                        outBarriers.push_back(barrier);
                    }

                    if (isReadAfterRead)
                    {
                        // Widen the state, so that the next write waits on every reader and not just the most recent.
                        old.stage = old.stage | use.stage;
                        old.access = old.access | use.access;
                    }
                    else
                    {
                        old = MipState{
                            .layout = use.layout,
                            .stage = use.stage,
                            .access = use.access
                        };
                    }
                }
            }
        }
    }
}