#ifndef LITL_ENGINE_SCENE_VIEW_H__
#define LITL_ENGINE_SCENE_VIEW_H__

#include <memory>
#include <span>
#include <vector>

#include "litl-core/api.hpp"
#include "litl-core/math/bounds.hpp"
#include "litl-ecs/entity/entity.hpp"
#include "litl-ecs/component/component.hpp"
#include "litl-engine/objects/objectHandles.hpp"
#include "litl-engine/scene/partition/scenePartition.hpp"

namespace litl
{
    class SceneManager;
    class Scene;
    class Camera;
    struct Transform;

    /// <summary>
    /// Provides a read-only view into the current active scene.
    /// This provides a set of operations that are safe to perform in a parallel system.
    /// </summary>
    class SceneView
    {
    public:

        LITL_API SceneView();
        LITL_API ~SceneView();

        /// <summary>
        /// Returns true if the entity is present in the scene.
        /// </summary>
        /// <param name="entity"></param>
        /// <returns></returns>
        [[nodiscard]] LITL_API bool isPresent(Entity entity) const noexcept;

        /// <summary>
        /// Adds the entity to the scene.
        /// This is not needed if the entity is made via EntityCommands.
        /// 
        /// Note that this method is not thread-safe and should only be invoked from
        /// the main thread at a sync point.
        /// </summary>
        /// <param name="entity"></param>
        /// <param name="transform"></param>
        LITL_API void track(Entity entity, Transform const& transform) noexcept;

        /// <summary>
        /// Adds the entity to the scene.
        /// This is not needed if the entity is made via EntityCommands.
        /// 
        /// Note that this method is not thread-safe and should only be invoked from
        /// the main thread at a sync point.
        /// </summary>
        /// <param name="entity"></param>
        /// <param name="transform"></param>
        /// <param name="bounds"></param>
        LITL_API void track(Entity entity, Transform const& transform, bounds::AABB bounds) noexcept;

        /// <summary>
        /// Returns the parent of the entity. If it has no parent, returns Entity::null().
        /// </summary>
        /// <param name="entity"></param>
        /// <returns></returns>
        [[nodiscard]] LITL_API Entity getParent(Entity entity) const noexcept;

        /// <summary>
        /// Returns all entities that are children of the specified entity.
        /// </summary>
        /// <param name="entity"></param>
        /// <returns></returns>
        [[nodiscard]] LITL_API std::vector<Entity> getChildren(Entity entity) const noexcept;

        /// <summary>
        /// Appends all children of the specified entity to the provided vector.
        /// Returns the number of children added.
        /// </summary>
        /// <param name="entity"></param>
        /// <param name="children"></param>
        LITL_API uint32_t getChildren(Entity entity, std::vector<Entity>& children) const noexcept;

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
        /// As such, the matrix may be up to one frame stale.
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
        /// Retrieves the previously calculated world position for the specified entity.
        /// World positions (as part of world matrices) are calculated once per frame immediately prior to the PreRender ECS grouping.
        /// As such, the position may be up to one frame stale.
        /// </summary>
        /// <param name="entity"></param>
        /// <returns></returns>
        [[nodiscard]] LITL_API vec3 getWorldPosition(Entity entity) const noexcept;

        /// <summary>
        /// Returns all entities that are within or intersect the specified AABB.
        /// </summary>
        /// <param name="aabb"></param>
        /// <param name="entities"></param>
        /// <param name="sorted">If true, entities will be returned based on distance to the AABB center in ascending order.</param>
        LITL_API void query(bounds::AABB aabb, std::vector<PartitionQueryResult>& entities, bool sorted, uint32_t limit = 0u) const noexcept;

        /// <summary>
        /// Returns all entities that within or intersect the specified AABB and that have the specified component attached to them.
        /// </summary>
        /// <param name="aabb"></param>
        /// <param name="componentType"></param>
        /// <param name="entities"></param>
        /// <param name="sorted">If true, entities will be returned based on distance to the AABB center in ascending order.</param>
        LITL_API void query(bounds::AABB aabb, ComponentTypeId componentType, std::vector<PartitionQueryResult>& entities, bool sorted, uint32_t limit = 0u) const noexcept;

        /// <summary>
        /// Returns all entities that within or intersect the specified AABB and that have the specified component attached to them.
        /// </summary>
        /// <param name="aabb"></param>
        /// <param name="entities"></param>
        /// <param name="sorted">If true, entities will be returned based on distance to the AABB center in ascending order.</param>
        template<ValidComponentType T>
        void query(bounds::AABB aabb, std::vector<PartitionQueryResult>& entities, bool sorted, uint32_t limit = 0u)
        {
            query(aabb, ComponentDescriptor::get<T>()->id, entities, sorted, limit);
        }

        /// <summary>
        /// Returns all entities that are within or intersect the specified Sphere.
        /// </summary>
        /// <param name="sphere"></param>
        /// <param name="entities"></param>
        /// <param name="sorted">If true, entities will be returned based on distance to the sphere center in ascending order.</param>
        LITL_API void query(bounds::Sphere sphere, std::vector<PartitionQueryResult>& entities, bool sorted, uint32_t limit = 0u) const noexcept;
        
        /// <summary>
        /// Returns all entities that are within or intersects the specified Sphere and that have the specified component attached to them.
        /// </summary>
        /// <param name="sphere"></param>
        /// <param name="componentType"></param>
        /// <param name="entities"></param>
        /// <param name="sorted">If true, entities will be returned based on distance to the sphere center in ascending order.</param>
        LITL_API void query(bounds::Sphere sphere, ComponentTypeId componentType, std::vector<PartitionQueryResult>& entities, bool sorted, uint32_t limit = 0u) const noexcept;

        /// <summary>
        /// Returns all entities that are within or intersects the specified Sphere and that have the specified component attached to them.
        /// </summary>
        /// <typeparam name="T"></typeparam>
        /// <param name="sphere"></param>
        /// <param name="entities"></param>
        /// <param name="sorted">If true, entities will be returned based on distance to the sphere center in ascending order.</param>
        template<ValidComponentType T>
        void query(bounds::Sphere sphere, std::vector<PartitionQueryResult>& entities, bool sorted, uint32_t limit = 0u) const noexcept
        {
            query(sphere, ComponentDescriptor::get<T>()->id, entities, sorted, limit);
        }

        /// <summary>
        /// Returns all entities that are within or intersect the specified Frustum.
        /// </summary>
        /// <param name="frustum"></param>
        /// <param name="entities"></param>
        /// <param name="sorted">If true, entities will be returned based on distance to the frustum near plane in ascending order.</param>
        LITL_API void query(bounds::Frustum frustum, std::vector<PartitionQueryResult>& entities, bool sorted, uint32_t limit = 0u) const noexcept;

        /// <summary>
        /// Returns all entities that are within or intersect the specified Frustum and that have the specified component attached to them.
        /// </summary>
        /// <param name="frustum"></param>
        /// <param name="componentType"></param>
        /// <param name="entities"></param>
        /// <param name="sorted">If true, entities will be returned based on distance to the frustum near plane in ascending order.</param>
        LITL_API void query(bounds::Frustum frustum, ComponentTypeId componentType, std::vector<PartitionQueryResult>& entities, bool sorted, uint32_t limit = 0u) const noexcept;

        /// <summary>
        /// Returns all entities that are within or intersect the specified Frustum and that have the specified component attached to them.
        /// </summary>
        /// <param name="frustum"></param>
        /// <param name="entities"></param>
        /// <param name="sorted">If true, entities will be returned based on distance to the frustum near plane in ascending order.</param>
        template<ValidComponentType T>
        void query(bounds::Frustum frustum, std::vector<PartitionQueryResult>& entities, bool sorted, uint32_t limit = 0u) const noexcept
        {
            query(frustum, ComponentDescriptor::get<T>()->id, entities, sorted, limit);
        }

        /// <summary>
        /// Sets the specified valid camera handle as the main camera.
        /// The main camera is the one used to render to the primary swapchain render target.
        /// </summary>
        /// <param name="handle"></param>
        LITL_API void setMainCamera(CameraHandle handle) const noexcept;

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

        friend class SceneManager;

        void setViewedScene(std::shared_ptr<Scene> scene) noexcept;

        std::shared_ptr<Scene> m_pActiveScene;
    };
}

#endif