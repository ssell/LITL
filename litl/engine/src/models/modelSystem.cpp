#include "litl-core/assert.hpp"
#include "litl-engine/models/modelManager.hpp"
#include "litl-engine/models/modelSystem.hpp"

namespace litl
{
    void ModelSystem::setup(ServiceProvider& services)
    {
        m_pModelManager = services.get<ModelManager>();

        LITL_FATAL_ASSERT_MSG((m_pModelManager != nullptr), "Failed to inject ModelManager into ModelSystem");
    }

    void ModelSystem::prepare()
    {

    }

    void ModelSystem::update(SystemData const& data, Entity entity, Model const& model, Transform const& transform)
    {
        // This does not see entities that no longer have a Model, so the ModelManager does everything else later on.
        m_pModelManager->markActive({}, entity);
    }
}
