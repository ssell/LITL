#include <atomic>
#include <mutex>

#include "litl-core/containers/pagedVector.hpp"
#include "litl-ecs/entity/entityRegistry.hpp"
#include "litl-ecs/archetype/archetypeRegistry.hpp"

namespace litl
{
    struct EntityRegistryState
    {
        /// <summary>
        /// Growing buffer of all entities.
        /// </summary>
        PagedVector<EntityRecord> entityRecords;

        /// <summary>
        /// Entities that have been "deleted" and their index has been freed up.
        /// </summary>
        std::vector<uint32_t> deadEntities;
    };

    namespace
    {
        EntityRegistryState& instance()
        {
            static EntityRegistryState state;
            return state;
        }
    }

    EntityRecord EntityRegistry::create() noexcept
    {
        EntityRegistryState& registry = instance();
        uint32_t index = static_cast<uint32_t>(registry.entityRecords.size());

        if (!registry.deadEntities.empty())
        {
            index = registry.deadEntities.back();
            registry.deadEntities.pop_back();
        }
        else
        {
            registry.entityRecords.emplace_back(
                Entity{
                    .index = index,
                    .version = 1
                });
        }

        return registry.entityRecords[index];
    }

    std::vector<EntityRecord> EntityRegistry::createMany(uint32_t count) noexcept
    {
        std::vector<EntityRecord> result;
        result.reserve(count);

        EntityRegistryState& registry = instance();

        // For simplicity, reuse only if we have enough dead to satisfy the count
        if (registry.deadEntities.size() >= count)
        {
            for (auto i = static_cast<uint32_t>(0); i < count; ++i)
            {
                auto index = registry.deadEntities.back();
                registry.deadEntities.pop_back();
                result.emplace_back(registry.entityRecords[index]);
            }
        }
        else
        {
            const uint32_t firstIndex = registry.entityRecords.size();
            const uint32_t endIndex = firstIndex + count;

            for (auto index = firstIndex; index < endIndex; ++index)
            {
                registry.entityRecords.emplace_back(
                    Entity{
                        .index = index,
                        .version = 1
                    });

                result.emplace_back(registry.entityRecords[index]);
            }
        }
        return result;
    }

    void EntityRegistry::destroy(Entity entity) noexcept
    {
        if (!isAlive(entity))
        {
            return;
        }

        auto& record = instance().entityRecords[entity.index];

        if (record.entity.version == entity.version)
        {
            // Take the entity out of its archetype completely. If its old handle stayed behind in a chunk, then a later
            // swap of that slot could be mistaken for the entity that reuses the index. Must happen while still alive.
            ArchetypeRegistry::destroy(EntityRecord{ record });

            record.entity.version++;    // increment on death to invalidate any lingering handles
            instance().deadEntities.emplace_back(record.entity.index);
        }
    }

    void EntityRegistry::destroy(EntityRecord entityRecord) noexcept
    {
        destroy(entityRecord.entity);
    }

    void EntityRegistry::destroyMany(std::initializer_list<Entity> entities) noexcept
    {
        for (auto entity : entities)
        {
            destroy(entity);
        }
    }

    void EntityRegistry::destroyMany(std::initializer_list<EntityRecord> entityRecords) noexcept
    {
        for (auto entityRecord : entityRecords)
        {
            destroy(entityRecord.entity);
        }
    }

    void EntityRegistry::destroyMany(std::span<Entity const> entities) noexcept
    {
        for (auto i = 0; i < entities.size(); ++i)
        {
            destroy(entities[i]);
        }
    }

    void EntityRegistry::destroyMany(std::span<EntityRecord const> entityRecords) noexcept
    {
        for (auto i = 0; i < entityRecords.size(); ++i)
        {
            destroy(entityRecords[i].entity);
        }
    }

    EntityRecord EntityRegistry::getRecord(Entity entity) noexcept
    {
        return instance().entityRecords[entity.index];
    }

    void EntityRegistry::updateRecordArchetype(Entity entity, Archetype* archetype, uint32_t archetypeIndex) noexcept
    {
        if (isAlive(entity))
        {
            instance().entityRecords[entity.index].update(archetype, archetypeIndex);
        }
    }

    void EntityRegistry::updateRecordArchetypeIndex(Entity entity, uint32_t archetypeIndex) noexcept
    {
        if (isAlive(entity))
        {
            instance().entityRecords[entity.index].archetypeIndex = archetypeIndex;
        }
    }

    bool EntityRegistry::isAlive(Entity entity) noexcept
    {
        auto const& records = instance().entityRecords;
        return !entity.isNull() && (entity.index < records.size()) && (records[entity.index].entity.version == entity.version);
    }

    void EntityRegistry::clear() noexcept
    {
        auto& registry = instance();

        // Also empty the archetypes, otherwise they keep entities that no longer have a record.
        for (size_t i = 0; i < registry.entityRecords.size(); ++i)
        {
            ArchetypeRegistry::destroy(EntityRecord{ registry.entityRecords[i] });
        }

        registry.deadEntities.clear();
        registry.entityRecords.clear();
    }
}