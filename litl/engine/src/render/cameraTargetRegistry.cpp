#include <format>

#include "litl-core/logging/logging.hpp"
#include "litl-engine/objects/objectPool.hpp"
#include "litl-engine/objects/texture.hpp"
#include "litl-engine/render/cameraTargetRegistry.hpp"
#include "litl-engine/render/resourceStateTracker.hpp"

namespace litl
{
    static_assert(constants::MaxCameraTargetMips == ResourceStateTracker::MaxTrackedMips, "Camera targets may not have more mips than the ResourceStateTracker can track");

    void CameraTargetRegistry::setup(ObjectPool& objectPool, ResourceStateTracker& stateTracker, uint32_t graceFrames) noexcept
    {
        m_pObjectPool = &objectPool;
        m_pStateTracker = &stateTracker;
        m_graceFrames = graceFrames;
    }

    void CameraTargetRegistry::destroy() noexcept
    {
        for (auto& entry : m_entries)
        {
            if (entry.active)
            {
                releaseEntry(entry);
            }
        }

        m_pObjectPool = nullptr;
        m_pStateTracker = nullptr;
    }

    CameraTargets const* CameraTargetRegistry::acquire(CameraHandle camera, uint32_t width, uint32_t height, CameraFeatureFlag features, uint32_t frame) noexcept
    {
        if ((m_pObjectPool == nullptr) || !camera.isValid() || (width == 0u) || (height == 0u))
        {
            return nullptr;
        }

        const CameraTargetMask required = getTargetsForFeatures(features);
        Entry* entry = findEntry(camera);

        if (required == 0u)
        {
            // Nothing needed (e.g. every feature switched off). Don't hold memory for it.
            if (entry != nullptr)
            {
                releaseEntry(*entry);
            }

            return nullptr;
        }

        if (entry == nullptr)
        {
            entry = allocateEntry(camera);

            if (entry == nullptr)
            {
                logWarning("CameraTargetRegistry is full (", constants::MaxSceneCameras, " cameras). Camera ", camera.index, " gets no targets this frame.");
                return nullptr;
            }
        }
        else if (entry->frameLastAcquired == frame)
        {
            return &entry->targets;
        }

        entry->targets.width = width;
        entry->targets.height = height;

        bool historyRecreated = false;

        for (uint32_t i = 0u; i < CameraTargetCount; ++i)
        {
            const auto id = static_cast<CameraTargetId>(i);

            if ((required & toTargetMask(id)) != 0u)
            {
                if (ensureTarget(*entry, id) && getCameraTargetDescriptor(id).persistent)
                {
                    historyRecreated = true;
                }
            }
            else if (entry->targets.textures[i].isValid())
            {
                destroyTarget(*entry, id);
            }
        }

        entry->targets.features = features;

        updateHistory(*entry, historyRecreated, frame);
        entry->frameLastAcquired = frame;

        return &entry->targets;
    }

    void CameraTargetRegistry::releaseUnused(uint32_t frame) noexcept
    {
        for (auto& entry : m_entries)
        {
            if (entry.active && ((frame - entry.frameLastAcquired) > m_graceFrames))
            {
                releaseEntry(entry);
            }
        }
    }

    void CameraTargetRegistry::release(CameraHandle camera) noexcept
    {
        Entry* entry = findEntry(camera);

        if (entry != nullptr)
        {
            releaseEntry(*entry);
        }
    }

    void CameraTargetRegistry::invalidateHistory(CameraHandle camera) noexcept
    {
        Entry* entry = findEntry(camera);

        if (entry != nullptr)
        {
            entry->history.invalidate();
        }
    }

    void CameraTargetRegistry::markHistoryWritten(CameraHandle camera, mat4 const& viewProj, float exposure) noexcept
    {
        Entry* entry = findEntry(camera);

        if (entry != nullptr)
        {
            entry->history.markWritten(viewProj, exposure);
        }
    }

    CameraTargets const* CameraTargetRegistry::find(CameraHandle camera) const noexcept
    {
        const Entry* entry = findEntry(camera);
        return (entry != nullptr) ? &entry->targets : nullptr;
    }

    uint64_t CameraTargetRegistry::residentBytes() const noexcept
    {
        uint64_t bytes{ 0ull };

        const auto& cameraTargetDescriptors = getAllCameraTargetDescriptors();

        for (const auto& entry : m_entries)
        {
            if (!entry.active)
            {
                continue;
            }

            for (uint32_t i = 0u; i < CameraTargetCount; ++i)
            {
                if (entry.targets.textures[i].isValid())
                {
                    bytes += estimateCameraTargetBytes(cameraTargetDescriptors[i], entry.targets.width, entry.targets.height);
                }
            }
        }

        return bytes;
    }

    uint32_t CameraTargetRegistry::activeCameraCount() const noexcept
    {
        uint32_t count{ 0u };

        for (const auto& entry : m_entries)
        {
            count += entry.active ? 1u : 0u;
        }

        return count;
    }

    CameraTargetRegistry::Entry* CameraTargetRegistry::findEntry(CameraHandle camera) noexcept
    {
        for (auto& entry : m_entries)
        {
            if (entry.active && (entry.camera == camera))
            {
                return &entry;
            }
        }

        return nullptr;
    }

    CameraTargetRegistry::Entry const* CameraTargetRegistry::findEntry(CameraHandle camera) const noexcept
    {
        for (const auto& entry : m_entries)
        {
            if (entry.active && (entry.camera == camera))
            {
                return &entry;
            }
        }

        return nullptr;
    }

    CameraTargetRegistry::Entry* CameraTargetRegistry::allocateEntry(CameraHandle camera) noexcept
    {
        for (auto& entry : m_entries)
        {
            if (!entry.active)
            {
                entry = Entry{};
                entry.camera = camera;
                entry.active = true;
                return &entry;
            }
        }

        return nullptr;
    }

    bool CameraTargetRegistry::ensureTarget(Entry& entry, CameraTargetId id) noexcept
    {
        const CameraTargetDescriptor& desc = getCameraTargetDescriptor(id);
        const uint32_t index = static_cast<uint32_t>(id);
        const uint32_t width = getCameraTargetExtent(entry.targets.width, desc.extentShift);
        const uint32_t height = getCameraTargetExtent(entry.targets.height, desc.extentShift);
        const uint32_t mipCount = getCameraTargetMipCount(desc, width, height);

        TextureHandle& handle = entry.targets.textures[index];
        Texture* texture = handle.isValid() ? m_pObjectPool->getTexture(handle) : nullptr;

        if (texture != nullptr)
        {
            if ((texture->getWidth() == width) && (texture->getHeight() == height))
            {
                return false;
            }

            // Texture::resize keeps the mip count, so only resize in place when the new size still wants the same number of mips.
            // In place keeps the Texture (and its texture table slot) but swaps the underlying resource, which must be re-tracked.
            if (texture->getDescriptor().textureInfo.mipLevels == mipCount)
            {
                const TextureResourceHandle oldResource = texture->getTextureResourceHandle();

                if (texture->resize(width, height))
                {
                    m_pStateTracker->untrack(oldResource);
                    m_pStateTracker->track(texture->getTextureResourceHandle(), mipCount);
                    return true;
                }

                logWarning("Failed to resize camera target '", desc.name, "' for camera ", entry.camera.index, ". Recreating it.");
            }

            destroyTarget(entry, id);
        }

        const std::string name = std::format("LITL_INTERNAL_Camera{}_{}_{}", entry.camera.index, desc.name, m_nameCounter++);

        const TextureDescriptor textureDescriptor{
            .objectInfo = ObjectDescriptor{ .name = name },
            .textureInfo = TextureResourceDescriptor{
                .dimensions = TextureDimensions::Texture2D,
                .width = width,
                .height = height,
                .format = desc.format,
                .usage = desc.usage,                     // No TransferDest, so the Texture keeps no CPU-side pixel copy
                .memory = BufferMemoryType::Auto,
                .memoryUsage = BufferMemoryUsage::GpuOnly,
                .sharing = SharingMode::Exclusive,
                .mipLevels = mipCount,
                .residesInTextureTable = desc.inTextureTable,
                .name = name
            },
            .persistOnCpu = false
        };

        handle = m_pObjectPool->createTexture(textureDescriptor);
        texture = handle.isValid() ? m_pObjectPool->getTexture(handle) : nullptr;

        if (texture == nullptr)
        {
            logWarning("Failed to create camera target '", desc.name, "' for camera ", entry.camera.index);
            handle = {};
            return false;
        }

        m_pStateTracker->track(texture->getTextureResourceHandle(), mipCount);

        return true;
    }

    void CameraTargetRegistry::destroyTarget(Entry& entry, CameraTargetId id) noexcept
    {
        TextureHandle& handle = entry.targets.textures[static_cast<uint32_t>(id)];

        if (!handle.isValid())
        {
            return;
        }

        if (m_pObjectPool != nullptr)
        {
            Texture* texture = m_pObjectPool->getTexture(handle);

            if (texture != nullptr)
            {
                // Untrack as soon as the resource is queued for destruction, so a reused handle can't pick up stale state.
                if (m_pStateTracker != nullptr)
                {
                    m_pStateTracker->untrack(texture->getTextureResourceHandle());
                }

                m_pObjectPool->destroyTexture(handle);      // GPU resource goes through the renderer's deferred destruction
            }
        }

        handle = {};
    }

    void CameraTargetRegistry::releaseEntry(Entry& entry) noexcept
    {
        for (uint32_t i = 0u; i < CameraTargetCount; ++i)
        {
            destroyTarget(entry, static_cast<CameraTargetId>(i));
        }

        entry = Entry{};
    }

    void CameraTargetRegistry::updateHistory(Entry& entry, bool historyRecreated, uint32_t frame) noexcept
    {
        CameraTargets& targets = entry.targets;

        if (!has_any(targets.features, CameraFeatureFlagBits::Taa))
        {
            targets.historyIndex = 0u;
            targets.historyValid = false;
            entry.history = TaaHistory{};
            return;
        }

        entry.history.beginFrame(frame, historyRecreated);

        targets.historyIndex = entry.history.getCurrentIndex();
        targets.historyValid = entry.history.isPreviousValid();
        targets.historyViewProj = entry.history.getPreviousViewProj();
        targets.historyExposure = entry.history.getPreviousExposure();

        if (!targets.historyValid && (m_pObjectPool != nullptr) && (m_pStateTracker != nullptr))
        {
            // Its contents are meaningless now, so its next use discards instead of preserving them.
            const Texture* previous = m_pObjectPool->getTexture(targets.getHistoryPrevious());

            if (previous != nullptr)
            {
                m_pStateTracker->reset(previous->getTextureResourceHandle());
            }
        }
    }
}
