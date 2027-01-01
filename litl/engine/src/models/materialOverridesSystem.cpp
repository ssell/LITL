#include "litl-core/assert.hpp"
#include "litl-engine/models/materialOverridesManager.hpp"
#include "litl-engine/models/materialOverridesSystem.hpp"

namespace litl
{
    void MaterialOverridesSystem::setup(ServiceProvider& services)
    {
        m_pMaterialOverridesManager = services.get<MaterialOverridesManager>();

        LITL_FATAL_ASSERT_MSG((m_pMaterialOverridesManager != nullptr), "Failed to inject MaterialOverridesManager into MaterialOverridesSystem");
    }

    void MaterialOverridesSystem::prepare()
    {

    }

    void MaterialOverridesSystem::update(SystemData const& data, Entity entity, MaterialOverrides const& overrides)
    {
        // This does not see entities that no longer have a MaterialOverrides, so the MaterialOverridesManager does everything else later on.
        m_pMaterialOverridesManager->markActive({}, entity);
    }
}
