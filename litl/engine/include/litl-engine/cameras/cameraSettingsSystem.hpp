#ifndef LITL_ENGINE_CAMERAS_CAMERA_SETTINGS_SYSTEM_H__
#define LITL_ENGINE_CAMERAS_CAMERA_SETTINGS_SYSTEM_H__

#include <memory>

#include "litl-core/services/serviceProvider.hpp"
#include "litl-ecs/entity/entity.hpp"
#include "litl-ecs/system/systemData.hpp"
#include "litl-engine/cameras/cameraSettings.hpp"
#include "litl-engine/ecs/components/transform.hpp"

namespace litl
{
    class CameraManager;

    /// <summary>
    /// Tells the CameraManager which entities are cameras.
    /// </summary>
    class CameraSettingsSystem final
    {
    public:

        static constexpr bool RunsInEditMode = true;

        void setup(ServiceProvider& services);
        void prepare();
        void update(SystemData const& data, Entity entity, CameraSettings const& settings, Transform const& transform);

    private:

        std::shared_ptr<CameraManager> m_pCameraManager{ nullptr };
    };
}

#endif
