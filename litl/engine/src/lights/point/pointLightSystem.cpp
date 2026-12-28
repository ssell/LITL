#include "litl-core/assert.hpp"
#include "litl-engine/lights/point/pointLightSystem.hpp"
#include "litl-engine/lights/lightManager.hpp"

namespace litl
{
    void PointLightSystem::setup(ServiceProvider& services)
    {
        m_pLightManager = services.get<LightManager>();

        LITL_FATAL_ASSERT_MSG((m_pLightManager != nullptr), "Failed to inject LightManager into PointLightSystem");
    }

    void PointLightSystem::prepare()
    {

    }

    void PointLightSystem::update(SystemData const& data, Entity entity, PointLight const& light, Transform const& transform)
    {
        // The world matrices are still those of the previous frame at this point, so the LightManager reads the position itself later on.
        m_pLightManager->markActive({}, entity, light);
    }
}