#ifndef LITL_ENGINE_ECS_MODEL_INSTANTIATION_SYSTEM_H__
#define LITL_ENGINE_ECS_MODEL_INSTANTIATION_SYSTEM_H__

#include <memory>
#include "litl-engine/ecs/common.hpp"

namespace litl
{
    class AssetManager;
    class MaterialOverridesManager;
    class ObjectPool;

    /// <summary>
    /// Polls each frame to check the status of the model asset referenced by a PendingModelInstance component.
    /// If the model is in memory, then this system replaces the PendingModelInstance component with
    /// a ModelInstance component and creates all requisite other child entities and components (ModelRef, MaterialRef, etc.).
    /// 
    /// The entity with the PendingModelInstance component becomes the root entity for the fully loaded model.
    /// If the asset failed to load then the PendingModelInstance is replaced with a FailedModelInstance component.
    /// </summary>
    class ModelInstantiationSystem
    {
    public:

        /// <summary>
        /// Run exclusively (not parallel) as our update relies on creating new entries in the ObjectPool, which is not thread-safe.
        /// </summary>
        static constexpr SystemExecutionPolicy ExecutionPolicy = SystemExecutionPolicy::Exclusive;
        static constexpr bool RunsInEditMode = true;

        void setup(ServiceProvider& services);
        void prepare();
        void update(SystemData const& data, Entity entity, PendingModelInstance const& pendingModel, Transform const& transform, LocalBounds& localBounds);

    private:

        std::shared_ptr<AssetManager> m_pAssetManager{ nullptr };
        std::shared_ptr<ObjectPool> m_pObjectPool{ nullptr };
        std::shared_ptr<MaterialOverridesManager> m_pMaterialOverridesManager{ nullptr };
    };

    static_assert(GetSystemExecutionPolicy<ModelInstantiationSystem> == SystemExecutionPolicy::Exclusive);
}

#endif