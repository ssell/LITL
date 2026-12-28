#ifndef LITL_ENGINE_SCENE_TRANSFORMS_H__
#define LITL_ENGINE_SCENE_TRANSFORMS_H__

#include <cstdint>
#include <mutex>
#include <span>
#include <unordered_set>
#include <vector>

#include "litl-core/math/types.hpp"
#include "litl-ecs/entity/entity.hpp"

namespace litl
{
    /// <summary>
    /// The world matrices of all entities in the scene, for both the current and the previous frame.
    /// 
    /// Both are stored by GPU index for the renderer. That index changes whenever an entity is added, removed, or reparented,
    /// so what an entity's matrix was in the previous frame is tracked by the entity itself.
    /// </summary>
    class SceneTransforms
    {
    public:

        SceneTransforms() = default;
        ~SceneTransforms() = default;

        SceneTransforms(SceneTransforms const&) = delete;
        SceneTransforms& operator=(SceneTransforms const&) = delete;

        /// <summary>
        /// Ensures that there is sufficient room for at least the specified number of entities.
        /// </summary>
        /// <param name="entityCount"></param>
        void reserve(uint32_t entityCount) noexcept;

        /// <summary>
        /// Call once per frame, before setting the world matrices of that frame.
        /// </summary>
        void beginFrame() noexcept;

        /// <summary>
        /// Retrieves the most recently calculated world matrix for the entity stored at the specified GPU index.
        /// The world matrix may be up to a frame old depending on when it is being retrieved.
        /// 
        /// The GPU index is determined by the SceneGraph.
        /// </summary>
        [[nodiscard]] mat4 getWorldMatrix(uint32_t entityGpuIndex) const noexcept;

        /// <summary>
        /// Sets the world matrix for the entity at the specified GPU index, and with it the previous world matrix at that index.
        /// The GPU index is determined by the SceneGraph.
        /// 
        /// Call at most once per frame for each entity, and for a parent before its children.
        /// </summary>
        /// <param name="entity"></param>
        /// <param name="entityGpuIndex"></param>
        /// <param name="parentGpuIndex">The null index if the entity has no parent.</param>
        /// <param name="worldMatrix"></param>
        void setWorldMatrix(Entity entity, uint32_t entityGpuIndex, uint32_t parentGpuIndex, mat4 const& worldMatrix) noexcept;

        /// <summary>
        /// Makes the entity and all of its descendants start the next frame without motion. See SceneView::resetMotion.
        /// This is the only method that is thread-safe.
        /// </summary>
        void resetMotion(Entity entity) noexcept;

        /// <summary>
        /// Retrieves all world matrices.
        /// </summary>
        [[nodiscard]] std::span<mat4 const> getWorldMatrices() const noexcept;

        /// <summary>
        /// Retrieves the world matrices of the previous frame. Element N is for the same entity as element N of getWorldMatrices,
        /// even if that entity had a different GPU index in the previous frame.
        /// 
        /// Equal to the current world matrix if the entity was not in the scene in the previous frame, or if its motion was reset.
        /// </summary>
        [[nodiscard]] std::span<mat4 const> getPreviousWorldMatrices() const noexcept;

    private:

        /// <summary>
        /// The last world matrix that was set for an entity.
        /// </summary>
        struct LastTransform
        {
            mat4 worldMatrix{};
            Entity entity{ Entity::null() };        // Entity indices are reused, so this is checked to not inherit the motion of a destroyed entity.
            uint32_t frame{ 0u };
        };

        /// <summary>
        /// All entity world matrices. Indices correpsond to the entity GPU index.
        /// </summary>
        std::vector<mat4> m_worldMatrices;
        std::vector<mat4> m_previousWorldMatrices;

        /// <summary>
        /// If the motion of the entity was reset this frame, for its children to follow. Indices correspond to the entity GPU index.
        /// </summary>
        std::vector<uint8_t> m_wasReset;

        /// <summary>
        /// Indices correspond to Entity::index.
        /// </summary>
        std::vector<LastTransform> m_lastTransforms;

        std::unordered_set<Entity> m_frameResets;       // Applied this frame
        std::unordered_set<Entity> m_pendingResets;     // Requested for the next frame. Guarded by m_pendingResetsMutex.
        std::mutex m_pendingResetsMutex;

        uint32_t m_frame{ 0u };
    };
}

#endif
