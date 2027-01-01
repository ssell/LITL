#ifndef LITL_ENGINE_MODELS_MODEL_SYSTEM_H__
#define LITL_ENGINE_MODELS_MODEL_SYSTEM_H__

#include <memory>

#include "litl-core/services/serviceProvider.hpp"
#include "litl-ecs/entity/entity.hpp"
#include "litl-ecs/system/systemData.hpp"
#include "litl-engine/ecs/components/transform.hpp"
#include "litl-engine/models/model.hpp"

namespace litl
{
    class ModelManager;

    /// <summary>
    /// Tells the ModelManager which entities have a model.
    /// </summary>
    class ModelSystem final
    {
    public:

        static constexpr bool RunsInEditMode = true;

        void setup(ServiceProvider& services);
        void prepare();
        void update(SystemData const& data, Entity entity, Model const& model, Transform const& transform);

    private:

        std::shared_ptr<ModelManager> m_pModelManager{ nullptr };
    };
}

#endif
