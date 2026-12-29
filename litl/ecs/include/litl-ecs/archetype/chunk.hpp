#ifndef LITL_ENGINE_ECS_ARCHETYPE_CHUNK_H__
#define LITL_ENGINE_ECS_ARCHETYPE_CHUNK_H__

#include <bit>
#include <cstdint>
#include <optional>
#include <span>

#include "litl-core/api.hpp"
#include "litl-ecs/constants.hpp"
#include "litl-ecs/archetype/chunkLayout.hpp"
#include "litl-ecs/archetype/chunkHeader.hpp"

namespace litl
{
    /// <summary>
    /// An array of all the data for a single component type stored within a Chunk.
    /// The capacity and current number of components are stored in the ChunkHeader.
    /// </summary>
    struct ChunkComponentColumn
    {
        void* componentData;
    };

    /// <summary>
    /// A 16kb block of memory which stores components for N number of entities.
    /// Chunks are the fundamental unit of execution for our ECS implementation.
    /// The data layout for a Chunk is as follows:
    /// 
    /// - ChunkHeader
    /// - ChunkEntities
    /// - ChunkComponentColumn for Component A
    /// - ChunkComponentColumn for Component B
    /// - ChunkComponentColumn for Component C
    /// - ... etc ...
    /// </summary>
    class Chunk
    {
    public:

        LITL_API Chunk(uint32_t index, ChunkLayout const* layout);
        Chunk(Chunk const&) = delete;
        Chunk& operator=(Chunk const&) = delete;
        LITL_API ~Chunk();

        LITL_API ChunkHeader* getHeader() noexcept;
        LITL_API ChunkHeader const* getHeader() const noexcept;
        LITL_API uint32_t size() const noexcept;

        LITL_API std::byte* data() noexcept;

        LITL_API void incrementEntityCount() noexcept;
        LITL_API void decrementEntityCount() noexcept;
        LITL_API std::span<Entity const> getEntities(ChunkLayout const& layout) const noexcept;
        LITL_API void add(ChunkLayout const& layout, uint32_t addAtIndex, Entity entity) noexcept;
        LITL_API std::optional<Entity> removeAndSwap(ChunkLayout const& layout, uint32_t removeAtIndex, Chunk* swapFromChunk, uint32_t swapFromChunkIndex) noexcept;

        template<ValidComponentType ComponentType>
        ComponentType* getRawComponentArray(ChunkLayout const& layout) noexcept
        {
            return std::bit_cast<ComponentType*>(getComponentArray(layout, ComponentDescriptor::get<ComponentType>()->id));
        }

        template<ValidComponentType ComponentType>
        ComponentType* tryGetRawComponentArray(ChunkLayout const& layout) noexcept
        {
            auto* rawComponentArray = tryGetComponentArray(layout, ComponentDescriptor::get<ComponentType>()->id);

            if (rawComponentArray == nullptr)
            {
                return nullptr;
            }

            return std::bit_cast<ComponentType*>(rawComponentArray);
        }

        template<ValidComponentType ComponentType>
        std::span<ComponentType> getComponentArray(ChunkLayout const& layout) noexcept
        {
            auto header = getHeader();
            auto entityCount = header->count;

            return { getRawComponentArray<ComponentType>(layout), entityCount };
        }

        LITL_API std::byte const* getComponentArray(ChunkLayout const& layout, ComponentTypeId componentTypeId) const;
        LITL_API std::byte const* tryGetComponentArray(ChunkLayout const& layout, ComponentTypeId componentTypeId) const;
        LITL_API void setComponentValue(ChunkLayout const& layout, ComponentDescriptor const* component, uint32_t entityChunkIndex, void* from) noexcept;

    protected:

        Entity* getEntityPtr(ChunkLayout const& layout) noexcept;

    private:

        std::byte m_data[ecs::constants::chunk_size];
    };
}

#endif