#include "litl-core/assert.hpp"
#include "litl-engine/lights/directional/directionalLightSystem.hpp"
#include "litl-engine/lights/lightManager.hpp"

namespace litl
{
    void DirectionalLightSystem::setup(ServiceProvider& services)
    {
        m_pLightManager = services.get<LightManager>();

        LITL_FATAL_ASSERT_MSG((m_pLightManager != nullptr), "Failed to inject LightManager into DirectionalLightSystem");
    }

    void DirectionalLightSystem::prepare()
    {

    }

    void DirectionalLightSystem::update(SystemData const& data, Entity entity, DirectionalLight const& light, Transform const& transform)
    {
        // The world matrices are still those of the previous frame at this point, so the LightManager reads the direction itself later on.
        m_pLightManager->markActive({}, entity, light);
    }
}