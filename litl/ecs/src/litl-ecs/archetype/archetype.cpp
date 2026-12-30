#include <algorithm>
#include <optional>
#include <string_view>

#include "litl-core/math.hpp"
#include "litl-ecs/archetype/archetype.hpp"
#include "litl-ecs/entity/entityRegistry.hpp"

namespace litl
{
    Archetype::Archetype(std::string_view name, ArchetypeId registryId, uint64_t componentHash) :
        m_registryId(registryId),
        m_componentHash(componentHash),
        m_entityCount(0)
    {
        setDebugName(name);

        m_chunkLayout.archetype = this;
    }

    ArchetypeId Archetype::id() const noexcept
    {
        return m_registryId;
    }

    uint64_t Archetype::componentHash() const noexcept
    {
        return m_componentHash;
    }

    ArchetypeComponents const& Archetype::componentTypes() const noexcept
    {
        return m_components;
    }

    uint32_t Archetype::componentCount() const noexcept
    {
        return static_cast<uint32_t>(m_components.size());
    }

    uint32_t Archetype::entityCount() const noexcept
    {
        return m_entityCount;
    }

    ChunkLayout const& Archetype::chunkLayout() const noexcept
    {
        return m_chunkLayout;
    }

    Chunk& Archetype::getChunk(EntityRecord const record) noexcept
    {
        assert(record.archetype == this);
        assert(record.archetypeIndex < m_entityCount);

        return getChunk(record.archetypeIndex / m_chunkLayout.entityCapacity);
    }

    Chunk& Archetype::getChunk(uint32_t const index) noexcept
    {
        assert(index < m_chunks.size());
        return m_chunks[index];
    }

    uint32_t Archetype::chunkCount() const noexcept
    {
        // Return the number of populated chunks, not just m_chunks.size() which may contain empty chunks.
        if (m_entityCount == 0)
        {
            return 0;
        }
        else
        {
            // Round up, so that an exactly full chunk does not count the (possibly nonexistent) one after it.
            return ((m_entityCount - 1) / m_chunkLayout.entityCapacity) + 1;
        }
    }

    uint32_t Archetype::allocatedChunkCount() const noexcept
    {
        return static_cast<uint32_t>(m_chunks.size());
    }

    uint32_t Archetype::getNextIndex() noexcept
    {
        const auto chunkIndex = m_entityCount / m_chunkLayout.entityCapacity;

        if (chunkIndex >= m_chunks.size())
        {
            // All allocated chunks are full (or there are none yet). Chunks are kept when entities leave, so
            // an archetype that shrank and is growing again reuses its empty chunks instead of getting here.
            m_chunks.emplace_back(m_chunks.size(), &m_chunkLayout);
        }

        return m_entityCount++;
    }

    bool Archetype::hasComponent(ComponentTypeId componentTypeId) const noexcept
    {
        size_t unused = 0;
        return hasComponent(componentTypeId, unused);
    }

    bool Archetype::hasComponent(ComponentTypeId componentTypeId, size_t& index) const noexcept
    {
        for (auto i = 0; i < m_chunkLayout.componentTypeCount; ++i)
        {
            if (m_chunkLayout.componentOrder[i]->id == componentTypeId)
            {
                index = i;
                return true;
            }
        }

        return false;
    }

    void* Archetype::getRawComponent(EntityRecord record, ComponentTypeId componentTypeId) noexcept
    {
        size_t componentIndex = 0;

        if (!hasComponent(componentTypeId, componentIndex))
        {
            return nullptr;
        }

        const auto chunkElementIndex = record.archetypeIndex % m_chunkLayout.entityCapacity;
        return getChunk(record).data() + m_chunkLayout.componentOffsets[componentIndex] + (m_chunkLayout.componentOrder[componentIndex]->size * chunkElementIndex);
    }

    void Archetype::add(EntityRecord const& record) noexcept
    {
        const auto archetypeIndex = getNextIndex();
        const auto chunkIndex = archetypeIndex / m_chunkLayout.entityCapacity;
        const auto chunkElementIndex = archetypeIndex % m_chunkLayout.entityCapacity;

        m_chunks[chunkIndex].add(m_chunkLayout, chunkElementIndex, record.entity);

        EntityRegistry::updateRecordArchetype(record.entity, this, archetypeIndex);
    }

    void Archetype::setComponent(EntityRecord record, ComponentDescriptor const* component, void* from)
    {
        assert(record.archetype == this);
        assert(component != nullptr);
        assert(from != nullptr);

        auto& chunk = getChunk(record);
        auto entityChunkIndex = record.archetypeIndex % m_chunkLayout.entityCapacity;

        chunk.setComponentValue(m_chunkLayout, component, entityChunkIndex, from);
    }

    void Archetype::remove(EntityRecord const& record) noexcept
    {
        if (record.archetype != this || record.archetypeIndex >= m_entityCount)
        {
            return;
        }

        m_entityCount = max(m_entityCount - 1, 0u);

        // Get the chunk and element index for where we are removing
        const auto removeFromArchetypeIndex = record.archetypeIndex;
        const auto removeFromChunkIndex = record.archetypeIndex / m_chunkLayout.entityCapacity;
        const auto removeFromChunkElementIndex = record.archetypeIndex % m_chunkLayout.entityCapacity;

        // Get the chunk and element index for the entity we swapping into our newly opened spot.
        const auto swapWithChunkIndex = m_entityCount / m_chunkLayout.entityCapacity;
        const auto swapWithChunkElementIndex = m_entityCount % m_chunkLayout.entityCapacity;

        auto* removeFromChunk = &m_chunks[removeFromChunkIndex];
        auto* swapWithChunk = &m_chunks[swapWithChunkIndex];

        auto swappedEntity = removeFromChunk->removeAndSwap(m_chunkLayout, removeFromChunkElementIndex, swapWithChunk, swapWithChunkElementIndex);

        if (swappedEntity.has_value())
        {
            EntityRegistry::updateRecordArchetypeIndex(*swappedEntity, removeFromArchetypeIndex);
        }

        EntityRegistry::updateRecordArchetype(record.entity, nullptr, 0);
    }

    void Archetype::destroy(EntityRecord const& record) noexcept
    {
        if (record.archetype != this || record.archetypeIndex >= m_entityCount)
        {
            return;
        }

        auto* chunkData = m_chunks[record.archetypeIndex / m_chunkLayout.entityCapacity].data();
        const auto chunkElementIndex = record.archetypeIndex % m_chunkLayout.entityCapacity;

        for (auto i = 0u; i < m_chunkLayout.componentTypeCount; ++i)
        {
            const auto* component = m_chunkLayout.componentOrder[i];
            component->destroy(chunkData + m_chunkLayout.componentOffsets[i] + (chunkElementIndex * component->size));
        }

        remove(record);
    }

    void Archetype::move(EntityRecord const& record, Archetype* to) noexcept
    {
        if ((record.archetype != this) || (to == this))
        {
            return;
        }

        // Get the chunk and element index for where we are removing
        const auto fromArchetypeIndex = record.archetypeIndex;
        const auto fromChunkIndex = fromArchetypeIndex / m_chunkLayout.entityCapacity;
        const auto fromChunkElementIndex = fromArchetypeIndex % m_chunkLayout.entityCapacity;

        // Get the chunk and element index for where we are adding to
        const auto toArchetypeIndex = to->getNextIndex();
        const auto toChunkIndex = toArchetypeIndex / to->m_chunkLayout.entityCapacity;
        const auto toChunkElementIndex = toArchetypeIndex % to->m_chunkLayout.entityCapacity;

        auto fromChunkData = m_chunks[fromChunkIndex].data();
        auto toChunkData = to->m_chunks[toChunkIndex].data();

        // Move entity
        auto fromChunkEntityAddr = (fromChunkData + m_chunkLayout.entityArrayOffset + (fromChunkElementIndex * sizeof(Entity)));
        auto toChunkEntityAddr = (toChunkData + to->m_chunkLayout.entityArrayOffset + (toChunkElementIndex * sizeof(Entity)));
        new (toChunkEntityAddr) Entity(std::move(*reinterpret_cast<Entity*>(fromChunkEntityAddr)));

        // Move components into the new archetype AND instantiate any missing ones
        ComponentDescriptor const* component = nullptr;
        std::byte* componentAddress = nullptr;
        size_t componentIndex = 0;

        for (auto i = 0; i < to->m_chunkLayout.componentTypeCount; ++i)
        {
            // A component in the new archetype.
            component = to->m_chunkLayout.componentOrder[i];
            componentAddress = (toChunkData + to->m_chunkLayout.componentOffsets[i] + (toChunkElementIndex * component->size));
            componentIndex = static_cast<size_t>(0);

            // Does this entity already have this component?
            if (hasComponent(component->id, componentIndex))
            {
                auto fromComponentAddress = (fromChunkData + m_chunkLayout.componentOffsets[componentIndex] + (fromChunkElementIndex * component->size));
                component->move(fromComponentAddress, componentAddress);
            }
            // Otherwise instantiate a new component
            else
            {
                component->build(componentAddress);
            }
        }

        to->m_chunks[toChunkIndex].incrementEntityCount();

        // Destroy any components not making it into the new archetype (make sure the destructors are called)
        for (auto i = 0; i < m_chunkLayout.componentTypeCount; ++i)
        {
            component = m_chunkLayout.componentOrder[i];
            componentAddress = (fromChunkData + m_chunkLayout.componentOffsets[i] + (fromChunkElementIndex * component->size));

            if (!to->hasComponent(component->id, componentIndex))
            {
                component->destroy(componentAddress);
            }
        }

        // Remove the entity from this archetype (this calls m_entityCount--)
        remove(record);

        // Update it's record to point to it's new archetype
        EntityRegistry::updateRecordArchetype(record.entity, to, toArchetypeIndex);
    }
}