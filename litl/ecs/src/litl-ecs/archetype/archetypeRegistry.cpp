#include <algorithm>
#include <assert.h>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <sstream>
#include <unordered_map>
#include <vector>

#include "litl-core/hash.hpp"
#include "litl-core/containers/flatHashMap.hpp"
#include "litl-ecs/archetype/archetypeRegistry.hpp"

namespace litl
{
    struct ArchetypeRegistryState
    {
        std::mutex archetypeMutex;
        std::vector<std::unique_ptr<Archetype>> archetypes;
        FlatHashMap<uint64_t, uint32_t> archetypeMap;                                           // key = archetype component hash, value = archetypes index.
        std::unordered_map<ComponentTypeId, std::vector<ArchetypeId>> componentArchetypeMap;   // key = Component id, value = archetypes that have that component.
        std::vector<ArchetypeId> newArchetypes;
    };

    namespace
    {
        static ArchetypeRegistryState& instance() noexcept
        {
            // Ensure a single registry that persists for the lifetime of the application.
            // Also thread-safe, lazy, and handles static initialization ordering issues.
            static ArchetypeRegistryState registry;
            return registry;
        }
    }

    Archetype* ArchetypeRegistry::Empty() noexcept
    {
        static Archetype* EmptyArchetype = buildArchetype(ecs::constants::empty_archetype_id, {});
        return EmptyArchetype;
    }

    std::string buildArchetypeDebugName(uint64_t const archetypeHash, ArchetypeComponents const& components)
    {
        std::stringstream sstream;
        sstream << "[" << archetypeHash << "][";

        for (auto i = 0; i < components.size(); ++i)
        {
            auto component = ComponentDescriptor::get(components[i]);
            sstream << component->getDebugName();

            if (i < components.size() - 1)
            {
                sstream << ",";
            }
        }

        sstream << "]";
        return sstream.str();
    }

    Archetype* ArchetypeRegistry::buildArchetype(uint64_t const archetypeHash, ArchetypeComponents const& components) noexcept
    {
        auto& registry = instance();

        std::string name = "";

        if constexpr (LITL_DEBUG)
        {
            name = buildArchetypeDebugName(archetypeHash, components);
        }

        const auto newArchetypeIndex = static_cast<ArchetypeId>(registry.archetypes.size());
        const auto archetype = new Archetype(name, newArchetypeIndex, archetypeHash);

        populateChunkLayout(&archetype->m_chunkLayout, components);
        archetype->m_components.populate(&archetype->m_chunkLayout);

        registry.archetypes.push_back(std::unique_ptr<Archetype>(archetype));
        registry.newArchetypes.push_back(newArchetypeIndex);
        registry.archetypeMap.insert(archetypeHash, newArchetypeIndex);

        for (auto componentType : components.data())
        {
            if (componentType != ecs::constants::null_component_id)
            {
                registry.componentArchetypeMap[componentType].push_back(newArchetypeIndex);
            }
            else
            {
                break;
            }
        }

        return registry.archetypes[newArchetypeIndex].get();
    }

    void ArchetypeRegistry::refineComponentMask(std::vector<ComponentTypeId>& componentTypeIds) noexcept
    {
        // Sort and remove duplicates
        std::sort(componentTypeIds.begin(), componentTypeIds.end());
        componentTypeIds.erase(std::unique(componentTypeIds.begin(), componentTypeIds.end()), componentTypeIds.end());
    }

    Archetype* ArchetypeRegistry::getByComponents(ArchetypeComponents& components) noexcept
    {
        const auto archetypeHash = components.hash();
        auto& registry = instance();

        {
            std::lock_guard<std::mutex> lock(registry.archetypeMutex);

            const auto archetypeIndex = registry.archetypeMap.find(archetypeHash);

            if (archetypeIndex.has_value())
            {
                return registry.archetypes[*archetypeIndex].get();
            }
            else
            {
                return buildArchetype(archetypeHash, components);
            }
        }
    }

    Archetype* ArchetypeRegistry::getByComponents(std::initializer_list<ComponentTypeId> components) noexcept
    {
        ArchetypeComponents archetypeComponents{};

        for (auto component : components)
        {
            archetypeComponents.add(component);
        }

        return getByComponents(archetypeComponents);
    }

    std::span<ArchetypeId const> ArchetypeRegistry::getArchetypesWithComponent(ComponentTypeId component) noexcept
    {
        auto find = instance().componentArchetypeMap.find(component);

        if (find != instance().componentArchetypeMap.end())
        {
            return find->second;
        }

        return {};
    }

    Archetype* ArchetypeRegistry::getById(ArchetypeId const id) noexcept
    {
        assert(id < instance().archetypes.size());

        auto& archetypes = instance().archetypes;

        if (id < archetypes.size())
        {
            return archetypes[id].get();
        }

        return nullptr;
    }

    Archetype* ArchetypeRegistry::getByComponentHash(uint64_t const componentHash) noexcept
    {
        auto find = instance().archetypeMap.find(componentHash);

        if (find.has_value())
        {
            return instance().archetypes[*find].get();
        }

        return nullptr;
    }

    void ArchetypeRegistry::move(EntityRecord const& record, Archetype* from, Archetype* to) noexcept
    {
        // Every living entity should belong to an archetype. If it has no components it should be in the Empty archetype (ArchetypeRegistry::Empty())
        assert(from != nullptr);
        assert(to != nullptr);

        from->move(record, to);
    }

    void ArchetypeRegistry::destroy(EntityRecord const& record) noexcept
    {
        if (record.archetype != nullptr)
        {
            record.archetype->destroy(record);
        }
    }

    size_t ArchetypeRegistry::archetypeCount() noexcept
    {
        return instance().archetypes.size();
    }

    std::vector<ArchetypeId> ArchetypeRegistry::fetchNewArchetypes() noexcept
    {
        std::lock_guard<std::mutex> lock(instance().archetypeMutex);

        std::vector<ArchetypeId> newArchetypes(instance().newArchetypes);
        instance().newArchetypes.clear();

        return newArchetypes;
    }
}