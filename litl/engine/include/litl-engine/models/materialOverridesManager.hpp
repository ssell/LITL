#ifndef LITL_ENGINE_MODELS_MATERIAL_OVERRIDES_MANAGER_H__
#define LITL_ENGINE_MODELS_MATERIAL_OVERRIDES_MANAGER_H__

#include <memory>

#include "litl-core/api.hpp"
#include "litl-core/authority.hpp"
#include "litl-ecs/entity/entity.hpp"

namespace litl
{
    class Engine;
    class EngineCallbacks;
    class MaterialOverridesSystem;
    class ModelInstantiationSystem;
    class ServiceProvider;

    /// <summary>
    /// Copies the values of each MaterialOverrides to the material slots of the parts of its model.
    ///
    /// The slots are only written to when the component has changed or when the parts are new.
    /// </summary>
    class MaterialOverridesManager
    {
    public:

        LITL_API MaterialOverridesManager();
        LITL_API ~MaterialOverridesManager();

        MaterialOverridesManager(MaterialOverridesManager const&) = delete;
        MaterialOverridesManager& operator=(MaterialOverridesManager const&) = delete;

        void setup(Authority<Engine> auth, ServiceProvider& services) noexcept;

        /// <summary>
        /// Marks the entity as having overrides for this frame. Those that are not marked get the values of the material asset back. Can be called from any thread.
        /// </summary>
        void markActive(Authority<MaterialOverridesSystem> auth, Entity entity) noexcept;

        /// <summary>
        /// Tells that the parts of the model of the entity are new, and so are their slots. Can be called from any thread.
        /// </summary>
        void markInstantiated(Authority<ModelInstantiationSystem> auth, Entity entity) noexcept;

        /// <summary>
        /// Must come before the slots are sent to the GPU, see MaterialManager::onPreRender. New parts are then never drawn without their values.
        /// </summary>
        void onPreRender(Authority<EngineCallbacks> auth) noexcept;

    private:

        struct Impl;
        std::unique_ptr<Impl> m_pImpl;
    };
}

#endif
