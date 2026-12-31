#include <algorithm>

#include "litl-core/assert.hpp"
#include "litl-core/authority.hpp"
#include "litl-ecs/world.hpp"
#include "litl-engine/scene/scene.hpp"
#include "litl-engine/ecs/components/bounds.hpp"
#include "litl-engine/objects/objectPool.hpp"
#include "litl-engine/objects/camera.hpp"
#include "litl-engine/render/renderManager.hpp"
#include "litl-renderer/renderer.hpp"

namespace litl
{
    Scene::Scene(SceneConfiguration const& config, RenderManager const* renderManager, ObjectPool* objectPool, World* world)
    {
        switch (config.partition)
        {
        case ScenePartitionType::Null:
            m_partition.emplace<NullPartition>();
            break;

        case ScenePartitionType::UniformGrid:
            m_partition.emplace<UniformGridPartition>(config.uniformGridOptions);
            break;

        default:
            LITL_ASSERT_MSG(false, "Unsupported Scene Partition strategy.", );
        }

        m_pRenderManager = renderManager;
        m_pWorld = world;
        m_transforms.reserve(1024u);
        m_cameras.setup(objectPool);
    }

    Scene::~Scene()
    {
        // ... needed as this is stored in a shared_ptr ...
    }

    void Scene::track(Entity entity, Transform const& transform) noexcept
    {
        track(entity, transform, bounds::AABB::fromCenterHalfExtents(transform.getPosition(), vec3{ 0.5f, 0.5f, 0.5f }));
    }

    void Scene::track(Entity entity, Transform const& transform, bounds::AABB bounds) noexcept
    {
        m_graph.add(entity, transform);

        std::visit([&](auto& partition) 
        {
            partition.add(entity, bounds);
        }, m_partition);
    }

    void Scene::untrack(Entity entity) noexcept
    {
        m_graph.remove(entity);

        std::visit([&](auto& partition) 
        {
            partition.remove(entity);
        }, m_partition);
    }

    void Scene::update(Entity entity, bounds::AABB bounds) noexcept
    {
        std::visit([&](auto& partition) 
        { 
            partition.update(entity, bounds); 
        }, m_partition);
    }

    bool Scene::isPresent(Entity entity) const noexcept
    {
        return m_graph.isPresent(entity);
    }

    Entity Scene::getParent(Entity entity) const noexcept
    {
        return m_graph.getParent(entity);
    }

    void Scene::setParent(Entity child, Entity parent) noexcept
    {
        m_graph.setParent(child, parent);
    }

    std::vector<Entity> Scene::getChildren(Entity entity, bool recursive) const noexcept
    {
        return m_graph.getChildren(entity, recursive);
    }

    uint32_t Scene::getChildren(Entity entity, std::vector<Entity>& children, bool recursive) const noexcept
    {
        return m_graph.getChildren(entity, children, recursive);
    }

    uint32_t Scene::getRoots(std::vector<Entity>& roots) const noexcept
    {
        return m_graph.getRoots(roots);
    }

    uint32_t Scene::getGpuBufferIndex(Entity entity) const noexcept
    {
        return m_graph.getGpuBufferIndex(entity);
    }

    mat4 Scene::getWorldMatrix(Entity entity) const noexcept
    {
        uint32_t gpuBufferIndexForEntity = m_graph.getGpuBufferIndex(entity);

        if (gpuBufferIndexForEntity == constants::uint32_null_index)
        {
            return {};
        }
        else
        {
            return m_transforms.getWorldMatrix(gpuBufferIndexForEntity);
        }
    }

    std::span<mat4 const> Scene::getWorldMatrices() const noexcept
    {
        return m_transforms.getWorldMatrices();
    }

    std::span<mat4 const> Scene::getPreviousWorldMatrices() const noexcept
    {
        return m_transforms.getPreviousWorldMatrices();
    }

    void Scene::resetMotion(Entity entity) noexcept
    {
        m_transforms.resetMotion(entity);
    }

    void Scene::onPreRender(Authority<SceneManager> authority) noexcept
    {
        m_graph.update();           // Update the graph to account for structural changes: create, destroy, reparent.
        m_transforms.reserve(m_graph.count());
        m_transforms.beginFrame();

        std::visit([&](auto& partition) { partition.preUpdate(); }, m_partition);

        // Update the world transforms for the frame.
        for (auto sortedIndex : m_graph.m_sortedNodes)
        {
            auto entity = m_graph.m_nodeToEntity[sortedIndex];
            auto localTransform = m_pWorld->getComponent<Transform>(entity);

            if (localTransform.has_value())
            {
                // Calculate the new world matrix for the entity
                mat4 worldMatrix = localTransform->getWorldMatrix();
                uint32_t parentIndex = m_graph.m_nodeParent[sortedIndex];
                uint32_t parentGpuIndex = constants::uint32_null_index;

                if (parentIndex != constants::uint32_null_index)
                {
                    // This node has a parent. Use it to calculate the world transform.
                    parentGpuIndex = m_graph.m_nodeGpuIndex[parentIndex];

                    if (parentGpuIndex != constants::uint32_null_index)
                    {
                        worldMatrix = m_transforms.getWorldMatrix(parentGpuIndex) * worldMatrix;
                    }
                }

                // Set the world matrix in the scene transforms buffer
                uint32_t gpuIndex = m_graph.m_nodeGpuIndex[sortedIndex];

                if (gpuIndex != constants::uint32_null_index)
                {
                    m_transforms.setWorldMatrix(entity, gpuIndex, parentGpuIndex, worldMatrix);
                }

                // Update the entity bounds in the scene partition
                auto localBounds = m_pWorld->getComponent<LocalBounds>(entity);

                if (localBounds.has_value())
                {
                    // Update the scene partition with the world bounds
                    const bounds::AABB calculatedWorldBounds = localBounds.value().bounds.transformed(worldMatrix);

                    std::visit([&](auto& partition) 
                    { 
                        partition.update(entity, calculatedWorldBounds); 
                    }, m_partition);

                    // Update the WorldBounds component. This has no effect is the entity does not have the component already.
                    m_pWorld->setComponent<WorldBounds>(entity, WorldBounds{
                        .bounds = calculatedWorldBounds,
                        .version = localTransform->getVersion()
                    });
                }
            }
        }

        std::visit([&](auto& partition) { partition.postUpdate(); }, m_partition);

        // Update all cameras
        m_cameras.update();
        auto cameras = m_cameras.getCameras();

        for (auto* camera : cameras)
        {
            camera->setOutputVisible({}, m_pRenderManager->isOutputVisible(camera->getOutput()));

            auto entity = camera->getEntity();
            auto gpuIndex = m_graph.getGpuBufferIndex(entity);

            if (gpuIndex != constants::uint32_null_index)
            {
                if (camera->isMainCamera() || (camera->getOutput() == RenderOutput::Editor))
                {
                    // Set the aspect ratio to match the render target.
                    const auto viewport = m_pRenderManager->getOutputSize(camera->getOutput());
                    camera->setViewportSize(vec2{ static_cast<float>(viewport.width), static_cast<float>(viewport.height) });
                }
                else
                {
                    // ... todo ... will need to tie it to the associated render target ... which is also the long-term solution for the main camera ...
                }

                camera->update({}, m_transforms.getWorldMatrix(gpuIndex));
            }
        }
    }

    void Scene::query(bounds::AABB aabb, std::vector<PartitionQueryResult>& entities, bool sorted, uint32_t limit) const noexcept
    {
        std::visit([&](auto& partition)
        {
            partition.query(aabb, entities, limit);
        }, m_partition);

        if (sorted)
        {
            sortPartitionResults(entities);
        }
    }

    void Scene::query(bounds::AABB aabb, ComponentTypeId componentType, std::vector<PartitionQueryResult>& entities, bool sorted, uint32_t limit) const noexcept
    {
        std::visit([&](auto& partition)
        {
            partition.query(aabb, *m_pWorld, componentType, entities, limit);
        }, m_partition);

        if (sorted)
        {
            sortPartitionResults(entities);
        }
    }

    void Scene::query(bounds::Sphere sphere, std::vector<PartitionQueryResult>& entities, bool sorted, uint32_t limit) const noexcept
    {
        std::visit([&](auto& partition)
        {
            partition.query(sphere, entities, limit);
        }, m_partition);

        if (sorted)
        {
            sortPartitionResults(entities);
        }
    }

    void Scene::query(bounds::Sphere sphere, ComponentTypeId componentType, std::vector<PartitionQueryResult>& entities, bool sorted, uint32_t limit) const noexcept
    {
        std::visit([&](auto& partition)
        {
            partition.query(sphere, *m_pWorld, componentType, entities, limit);
        }, m_partition);

        if (sorted)
        {
            sortPartitionResults(entities);
        }
    }

    void Scene::query(bounds::Frustum frustum, std::vector<PartitionQueryResult>& entities, bool sorted, uint32_t limit) const noexcept
    {
        std::visit([&](auto& partition)
        {
            partition.query(frustum, entities, limit);
        }, m_partition);

        if (sorted)
        {
            sortPartitionResults(entities);
        }
    }

    void Scene::query(bounds::Frustum frustum, ComponentTypeId componentType, std::vector<PartitionQueryResult>& entities, bool sorted, uint32_t limit) const noexcept
    {
        std::visit([&](auto& partition)
        {
            partition.query(frustum, *m_pWorld, componentType, entities, limit);
        }, m_partition);

        if (sorted)
        {
            sortPartitionResults(entities);
        }
    }

    void Scene::setMainCamera(CameraHandle handle) noexcept
    {
        m_cameras.setMainCamera(handle);
    }

    CameraHandle Scene::getMainCameraHandle() const noexcept
    {
        return m_cameras.getMainCameraHandle();
    }

    Camera* Scene::getMainCamera() const noexcept
    {
        return m_cameras.getMainCamera();
    }

    std::span<Camera*> Scene::getCameras() noexcept
    {
        return m_cameras.getCameras();
    }

    void Scene::sortPartitionResults(std::vector<PartitionQueryResult>& results) noexcept
    {
        std::sort(results.begin(), results.end(), [](PartitionQueryResult const& a, PartitionQueryResult const& b) -> bool 
        {
            return a.distanceSquared < b.distanceSquared; 
        });
    }
}