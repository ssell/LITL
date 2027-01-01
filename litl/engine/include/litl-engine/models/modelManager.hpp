#ifndef LITL_ENGINE_MODELS_MODEL_MANAGER_H__
#define LITL_ENGINE_MODELS_MODEL_MANAGER_H__

#include <memory>

#include "litl-core/api.hpp"
#include "litl-core/authority.hpp"
#include "litl-ecs/entity/entity.hpp"

namespace litl
{
    class Engine;
    class EngineCallbacks;
    class ModelSystem;
    class ServiceProvider;

    /// <summary>
    /// Keeps what is shown for an entity the same as its Model component.
    ///
    /// When a Model is added, changed or removed, this destroys the parts of the previous model and adds a PendingModelInstance for the next one.
    /// The ModelInstantiationSystem does the rest once the model is loaded.
    /// </summary>
    class ModelManager
    {
    public:

        LITL_API ModelManager();
        LITL_API ~ModelManager();

        ModelManager(ModelManager const&) = delete;
        ModelManager& operator=(ModelManager const&) = delete;

        void setup(Authority<Engine> auth, ServiceProvider& services) noexcept;

        /// <summary>
        /// Marks the entity as having a model for this frame. Those that are not marked lose their parts. Can be called from any thread.
        /// </summary>
        void markActive(Authority<ModelSystem> auth, Entity entity) noexcept;

        /// <summary>
        /// Compares each Model with how it was in the last frame. All changes to entities are made through the command buffer.
        /// </summary>
        void onPreLateUpdate(Authority<EngineCallbacks> auth) noexcept;

    private:

        struct Impl;
        std::unique_ptr<Impl> m_pImpl;
    };
}

#endif
