#include "litl-ecs/component/component.hpp"
#include "litl-engine/cameras/cameraSettings.hpp"
#include "litl-engine/ecs/engineComponents.hpp"
#include "litl-engine/ecs/components/bounds.hpp"
#include "litl-engine/ecs/components/cameraRef.hpp"
#include "litl-engine/ecs/components/editorOnly.hpp"
#include "litl-engine/ecs/components/materialRef.hpp"
#include "litl-engine/ecs/components/meshInstance.hpp"
#include "litl-engine/ecs/components/meshRef.hpp"
#include "litl-engine/ecs/components/modelInstance.hpp"
#include "litl-engine/ecs/components/modelPart.hpp"
#include "litl-engine/ecs/components/name.hpp"
#include "litl-engine/ecs/components/scale.hpp"
#include "litl-engine/ecs/components/transform.hpp"
#include "litl-engine/lights/directional/directionalLight.hpp"
#include "litl-engine/lights/point/pointLight.hpp"
#include "litl-engine/models/materialOverrides.hpp"
#include "litl-engine/models/model.hpp"

namespace litl
{
    void registerEngineComponents() noexcept
    {
        // Every LITL_REGISTER_COMPONENT in the engine must also be listed here.
        registerComponents<
            CameraRef,
            CameraSettings,
            DirectionalLight,
            EditorOnly,
            FailedMeshInstance,
            FailedModelInstance,
            LocalBounds,
            MaterialOverrides,
            MaterialRef,
            MeshRef,
            Model,
            ModelInstance,
            ModelPart,
            Name,
            NonUniformScale,
            PendingMeshInstance,
            PendingModelInstance,
            PointLight,
            Transform,
            VariableMaterialsRef,
            WorldBounds>();
    }
}
