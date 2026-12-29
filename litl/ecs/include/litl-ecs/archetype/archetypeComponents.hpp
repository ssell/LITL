#ifndef LITL_ECS_ARCHETYPE_COMPONENT_ARRAY_H__
#define LITL_ECS_ARCHETYPE_COMPONENT_ARRAY_H__

#include <array>
#include <span>

#include "litl-core/api.hpp"
#include "litl-ecs/constants.hpp"
#include "litl-ecs/component/component.hpp"
#include "litl-ecs/component/componentData.hpp"

namespace litl
{
    struct ChunkLayout;

    class ArchetypeComponents
    {
    public:

        LITL_API ArchetypeComponents();
        LITL_API ArchetypeComponents(std::span<ComponentTypeId> components);

        LITL_API ComponentTypeId const& operator[](size_t index) const noexcept;

        LITL_API void populate(ChunkLayout const* layout) noexcept;
        LITL_API bool add(ComponentTypeId component) noexcept;
        LITL_API bool add(std::span<ComponentTypeId> components) noexcept;
        LITL_API bool add(std::span<ComponentData> components) noexcept;
        LITL_API bool remove(ComponentTypeId component) noexcept;
        LITL_API bool remove(std::span<ComponentTypeId> components) noexcept;
        LITL_API bool has(ComponentTypeId component) const noexcept;
        LITL_API std::array<ComponentTypeId, ecs::constants::max_components> const& data() const noexcept;

        LITL_API size_t size() const noexcept;
        LITL_API size_t capacity() const noexcept;
        LITL_API uint64_t hash() noexcept;
        LITL_API bool dirty() const noexcept;

    protected:

    private:

        std::array<ComponentTypeId, ecs::constants::max_components> m_components{};
        size_t m_size{ 0 };
        uint64_t m_hash{ 0 };
        bool m_hashDirty{ false };
    };

    template<ValidComponentType ComponentType>
    void foldComponentTypesIntoArchetype(ArchetypeComponents& components)
    {
        components.add(ComponentDescriptor::get<ComponentType>()->id);
    }
}

#endif