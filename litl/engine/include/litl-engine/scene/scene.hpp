#ifndef LITL_ENGINE_SCENE_H__
#define LITL_ENGINE_SCENE_H__

#include <variant>

#include "litl-core/api.hpp"
#include "litl-core/authority.hpp"
#include "litl-core/math/bounds.hpp"
#include "litl-engine/scene/sceneConfiguration.hpp"
#include "litl-engine/ecs/components/transform.hpp"
#include "litl-engine/scene/sceneGraph.hpp"
#include "litl-engine/scene/sceneTransforms.hpp"
#include "litl-engine/scene/sceneCameras.hpp"
#include "litl-engine/scene/partition/scenePartition.hpp"
#include "litl-engine/scene/partition/nullPartition.hpp"
#include "litl-engine/scene/partition/uniformGridPartition.hpp"

namespace litl
{
    class SceneManager;
    class RenderManager;
    class ObjectPool;
    class World;

    /// <summary>
    /// Responsible for tracking entities and their relationships to each other.
    /// 
    /// The Scene itself should generally not be used directly. Instead either a SceneView
    /// for read/query operations or EntityCommands for structural changes should be used.
    /// This is because Scene, and its underlying classes such as SceneGraph, ScenePartition, etc.
    /// are not thread-safe by default.
    /// </summary>
    class Scene
    {
    public:

        LITL_API Scene(SceneConfiguration const& config, RenderManager const* renderManager, ObjectPool* objectPool, World* world);
        LITL_API ~Scene();

        Scene(Scene const&) = delete;
        Scene& operator=(Scene const&) = delete;

        /// <summary>
        /// Adds the entity to the scene.
        /// 
        /// As no bounds is provided, it will be tracked in the scene partition
        /// using an unit cube AABB.
        /// 
        /// Must call sync for all changes to take effect.
        /// </summary>
        /// <param name="entity"></param>
        /// <param name="transform"></param>
        LITL_API void track(Entity entity, Transform const& transform) noexcept;

        /// <summary>
        /// Adds the entity to the scene.
        /// Must call sync for all changes to take effect.
        /// </summary>
        /// <param name="entity"></param>
        /// <param name="transform"></param>
        /// <param name="bounds"></param>
        LITL_API void track(Entity entity, Transform const& transform, bounds::AABB bounds) noexcept;

        /// <summary>
        /// Removes the entity from the scene.
        /// Must call sync for all changes to take effect.
        /// </summary>
        /// <param name="entity"></param>
        LITL_API void untrack(Entity entity) noexcept;

        /// <summary>
        /// Updates the local bounds of the entity in the scene.
        /// </summary>
        /// <param name="entity"></param>
        /// <param name="bounds"></param>
        LITL_API void update(Entity entity, bounds::AABB bounds) noexcept;

        /// <summary>
        /// Returns true if the entity is present in the scene.
        /// </summary>
        /// <param name="entity"></param>
        /// <returns></returns>
        [[nodiscard]] LITL_API bool isPresent(Entity entity) const noexcept;

        /// <summary>
        /// Returns the parent of the entity. If it has no parent, returns Entity::null().
        /// </summary>
        /// <param name="entity"></param>
        /// <returns></returns>
        [[nodiscard]] LITL_API Entity getParent(Entity entity) const noexcept;

        /// <summary>
        /// Sets the parent of the specified entity.
        /// If the parent is null this remove the entity from its parent.
        /// </summary>
        /// <param name="child"></param>
        /// <param name="parent"></param>
        LITL_API void setParent(Entity child, Entity parent) noexcept;

        /// <summary>
        /// Returns all entities that are children of the specified entity.
        /// </summary>
        /// <param name="entity"></param>
        /// <param name="recursive">If false, then only direct descendants (immediate children) will be returned.</param>
        /// <returns></returns>
        [[nodiscard]] LITL_API std::vector<Entity> getChildren(Entity entity, bool recursive = false) const noexcept;

        /// <summary>
        /// Appends all children of the specified entity to the provided vector.
        /// Returns the number of children added.
        /// </summary>
        /// <param name="entity"></param>
        /// <param name="children"></param>
        /// <param name="recursive">If false, then only direct descendants (immediate children) will be returned.</param>
        LITL_API uint32_t getChildren(Entity entity, std::vector<Entity>& children, bool recursive = false) const noexcept;

        /// <summary>
        /// Appends all entities that have no parent to the provided vector, in the order of their index. Returns the number of entities added.
        /// </summary>
        /// <param name="roots"></param>
        LITL_API uint32_t getRoots(std::vector<Entity>& roots) const noexcept;

        /// <summary>
        /// Returns the index into the GPU buffers which the entity occupies.
        /// </summary>
        /// <param name="entity"></param>
        /// <returns></returns>
        [[nodiscard]] LITL_API uint32_t getGpuBufferIndex(Entity entity) const noexcept;

        /// <summary>
        /// Retrieves the previously calculated world matrix for the specified entity.
        /// World matrices are calculated once per frame immediately prior the PreRender ECS grouping.
        /// As such the matrix may be up to one frame stale.
        /// </summary>
        /// <param name="entity"></param>
        /// <returns></returns>
        [[nodiscard]] LITL_API mat4 getWorldMatrix(Entity entity) const noexcept;

        /// <summary>
        /// Returns a read-only span of all entity world matrices.
        /// </summary>
        /// <returns></returns>
        [[nodiscard]] LITL_API std::span<mat4 const> getWorldMatrices() const noexcept;

        /// <summary>
        /// Returns a read-only span of all entity world matrices as of the previous frame, in the same order as getWorldMatrices.
        /// Equal to the current world matrix for an entity that is new to the scene, or whose motion was reset.
        /// </summary>
        /// <returns></returns>
        [[nodiscard]] LITL_API std::span<mat4 const> getPreviousWorldMatrices() const noexcept;

        /// <summary>
        /// Call when moving an entity somewhere else at once, such as a teleport or respawn. Otherwise it is treated as having travelled
        /// the whole distance within a frame, and temporal effects look for it at its old location. Descendants of the entity are included.
        /// 
        /// Applies to the next update of the world matrices, so call it in the same frame as changing the Transform and
        /// before the PreRender group. Not needed for new entities. May be called from a parallel system.
        /// </summary>
        /// <param name="entity"></param>
        LITL_API void resetMotion(Entity entity) noexcept;

        /// <summary>
        /// Invoked once per-frame immediately before the PreRender ECS group.
        /// Updates scene hierarchy, world transforms, and spatial partition.
        /// </summary>
        /// <param name="authority"></param>
        void onPreRender(Authority<SceneManager> authority) noexcept;

        /// <summary>
        /// Returns all entities that are within or intersect the specified AABB.
        /// </summary>
        /// <param name="aabb"></param>
        /// <param name="entities"></param>
        LITL_API void query(bounds::AABB aabb, std::vector<PartitionQueryResult>& entities, bool sorted, uint32_t limit) const noexcept;

        /// <summary>
        /// Returns all entities that within or intersect the specified AABB and that have the specified component attached to them.
        /// </summary>
        /// <param name="aabb"></param>
        /// <param name="componentType"></param>
        /// <param name="entities"></param>
        LITL_API void query(bounds::AABB aabb, ComponentTypeId componentType, std::vector<PartitionQueryResult>& entities, bool sorted, uint32_t limit) const noexcept;
        
        /// <summary>
        /// Returns all entities that are within or intersect the specified Sphere.
        /// </summary>
        /// <param name="sphere"></param>
        /// <param name="entities"></param>
        LITL_API void query(bounds::Sphere sphere, std::vector<PartitionQueryResult>& entities, bool sorted, uint32_t limit) const noexcept;

        /// <summary>
        /// Returns all entities that are within or intersects the specified Sphere and that have the specified component attached to them.
        /// </summary>
        /// <param name="sphere"></param>
        /// <param name="componentType"></param>
        /// <param name="entities"></param>
        LITL_API void query(bounds::Sphere sphere, ComponentTypeId componentType, std::vector<PartitionQueryResult>& entities, bool sorted, uint32_t limit) const noexcept;

        /// <summary>
        /// Returns all entities that are within or intersect the specified Frustum.
        /// </summary>
        /// <param name="frustum"></param>
        /// <param name="entities"></param>
        LITL_API void query(bounds::Frustum frustum, std::vector<PartitionQueryResult>& entities, bool sorted, uint32_t limit) const noexcept;

        /// <summary>
        /// Returns all entities that are within or intersect the specified Frustum and that have the specified component attached to them.
        /// </summary>
        /// <param name="frustum"></param>
        /// <param name="componentType"></param>
        /// <param name="entity"></param>
        LITL_API void query(bounds::Frustum frustum, ComponentTypeId componentType, std::vector<PartitionQueryResult>& entity, bool sorted, uint32_t limit) const noexcept;

        /// <summary>
        /// Sets the specified valid camera handle as the main camera.
        /// The main camera is the one used to render to the primary swapchain render target.
        /// </summary>
        /// <param name="handle"></param>
        LITL_API void setMainCamera(CameraHandle handle) noexcept;

        /// <summary>
        /// Returns the handle of the camera that was last designated as the main camera.
        /// If no main camera was set, or it has been destroyed, this may return an invalid handle.
        /// </summary>
        /// <returns></returns>
        LITL_API CameraHandle getMainCameraHandle() const noexcept;

        /// <summary>
        /// Returns the camera that was last designated as the main camera.
        /// If no main camera was set, or it has been destroyed, this may return null.
        /// </summary>
        /// <returns></returns>
        LITL_API Camera* getMainCamera() const noexcept;

        /// <summary>
        /// Returns all cameras. They are sorted according to their process order value.
        /// </summary>
        /// <returns></returns>
        LITL_API std::span<Camera*> getCameras() noexcept;

    protected:

    private:

        using ScenePartitionVariant = std::variant<
            NullPartition,
            UniformGridPartition
            /* add future partition strategies here */
        >;

        static void sortPartitionResults(std::vector<PartitionQueryResult>& results) noexcept;

        RenderManager const* m_pRenderManager{ nullptr };
        World* m_pWorld{ nullptr };
        SceneTransforms m_transforms;
        SceneGraph m_graph;
        ScenePartitionVariant m_partition;
        SceneCameras m_cameras;
    };
}

#endif