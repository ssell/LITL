#include "litl-core/assert.hpp"
#include "litl-engine/cameras/cameraManager.hpp"
#include "litl-engine/cameras/cameraSettingsSystem.hpp"

namespace litl
{
    void CameraSettingsSystem::setup(ServiceProvider& services)
    {
        m_pCameraManager = services.get<CameraManager>();

        LITL_FATAL_ASSERT_MSG((m_pCameraManager != nullptr), "Failed to inject CameraManager into CameraSettingsSystem");
    }

    void CameraSettingsSystem::prepare()
    {

    }

    void CameraSettingsSystem::update(SystemData const& data, Entity entity, CameraSettings const& settings, Transform const& transform)
    {
        // Cameras can only be created and destroyed on the main thread, so the CameraManager does everything else later on.
        m_pCameraManager->markActive({}, entity);
    }
}
