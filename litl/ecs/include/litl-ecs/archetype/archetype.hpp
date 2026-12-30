#ifndef LITL_ENGINE_ECS_ARCHETYPE_H__
#define LITL_ENGINE_ECS_ARCHETYPE_H__

#include <array>
#include <cassert>
#include <span>
#include <string_view>
#include <vector>

#include "litl-core/api.hpp"
#include "litl-core/debug.hpp"
#include "litl-core/containers/pagedVector.hpp"
#include "litl-ecs/constants.hpp"
#include "litl-ecs/component/component.hpp"
#include "litl-ecs/entity/entityRecord.hpp"
#include "litl-ecs/archetype/chunkLayout.hpp"
#include "litl-ecs/archetype/chunk.hpp"
#include "litl-ecs/archetype/archetypeComponents.hpp"

namespace litl
{
    class ArchetypeRegistry;
    class World;

    /// <summary>
    /// An Archetype is an ordered component set. All entities fit into exactly one Archetype.
    /// </summary>
    class Archetype : public DebugInfo
    {
    public:

        LITL_API ArchetypeId id() const noexcept;
        LITL_API uint64_t componentHash() const noexcept;
        LITL_API ArchetypeComponents const& componentTypes() const noexcept;
        LITL_API uint32_t componentCount() const noexcept;
        LITL_API uint32_t entityCount() const noexcept;

        LITL_API ChunkLayout const& chunkLayout() const noexcept;
        LITL_API Chunk& getChunk(EntityRecord record) noexcept;
        LITL_API Chunk& getChunk(uint32_t const index) noexcept;

        /// <summary>
        /// Number of chunks that currently hold entities.
        /// </summary>
        LITL_API uint32_t chunkCount() const noexcept;

        /// <summary>
        /// Number of chunks that exist, including empty ones that are kept for reuse.
        /// </summary>
        LITL_API uint32_t allocatedChunkCount() const noexcept;

        template<ValidComponentType ComponentType>
        ComponentType& getComponent(EntityRecord record) noexcept
        {
            auto& chunk = getChunk(record);
            return chunk.getComponentArray<ComponentType>(m_chunkLayout)[record.archetypeIndex % m_chunkLayout.entityCapacity];
        }

        template<ValidComponentType ComponentType>
        bool hasComponent()
        {
            return hasComponent(ComponentDescriptor::get<ComponentType>()->id);
        }

        LITL_API bool hasComponent(ComponentTypeId componentTypeId) const noexcept;
        LITL_API bool hasComponent(ComponentTypeId componentTypeId, size_t& index) const noexcept;

        template<ValidComponentType ComponentType>
        void setComponent(EntityRecord record, ComponentType const& component) noexcept
        {
            auto& chunk = getChunk(record);
            chunk.getComponentArray<ComponentType>(m_chunkLayout)[record.archetypeIndex % m_chunkLayout.entityCapacity] = component;
        }

        LITL_API void setComponent(EntityRecord record, ComponentDescriptor const* component, void* from);

        /// <summary>
        /// Returns a pointer to the component of the entity, or null if the archetype does not have it. See World::getRawComponent.
        /// </summary>
        [[nodiscard]] LITL_API void* getRawComponent(EntityRecord record, ComponentTypeId componentTypeId) noexcept;

    protected:

    private:

        Archetype(std::string_view name, uint32_t id, uint64_t componentHash);

        uint32_t getNextIndex() noexcept;

        /// <summary>
        /// Adds a new entity to this archetype. Used for when the entity is first being created for it's version.
        /// This will construct all of the components.
        /// </summary>
        /// <param name="record"></param>
        void add(EntityRecord const& record) noexcept;

        /// <summary>
        /// Removes an entity from this archetype. This does not destroy its components, which must already have been moved or destroyed.
        /// </summary>
        /// <param name="record"></param>
        void remove(EntityRecord const& record) noexcept;

        /// <summary>
        /// Destroys all components of an entity and removes it from this archetype.
        /// </summary>
        /// <param name="record"></param>
        void destroy(EntityRecord const& record) noexcept;

        /// <summary>
        /// Transfers the entity out of this archetype into the specified archetype.
        /// </summary>
        /// <param name="record"></param>
        /// <param name="to"></param>
        void move(EntityRecord const& record, Archetype* to) noexcept;

        const ArchetypeId m_registryId;
        const uint64_t m_componentHash;
        uint32_t m_entityCount;

        ChunkLayout m_chunkLayout;
        ArchetypeComponents m_components;
        PagedVector<Chunk, ecs::constants::chunks_per_page> m_chunks{};  // 16kb chunks * 16 = 256kb pages

        friend class ArchetypeRegistry;
        friend class World;
    };
}

#endif