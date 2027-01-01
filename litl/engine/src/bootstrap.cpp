#include "litl-engine/bootstrap.hpp"
#include "litl-engine/config.hpp"
#include "litl-engine/engineCallbacks.hpp"
#include "litl-engine/frameLimiter.hpp"
#include "litl-engine/assets/assetManager.hpp"
#include "litl-engine/cameras/cameraManager.hpp"
#include "litl-engine/cameras/cameraSettingsSystem.hpp"
#include "litl-engine/models/materialOverridesManager.hpp"
#include "litl-engine/models/materialOverridesSystem.hpp"
#include "litl-engine/models/modelManager.hpp"
#include "litl-engine/models/modelSystem.hpp"
#include "litl-engine/objects/objectPool.hpp"
#include "litl-engine/objects/material/materialManager.hpp"
#include "litl-engine/render/renderManager.hpp"
#include "litl-engine/lights/lightManager.hpp"
#include "litl-engine/lights/shadows/shadowManager.hpp"
#include "litl-engine/lights/directional/directionalLightSystem.hpp"
#include "litl-engine/lights/point/pointLightSystem.hpp"
#include "litl-engine/scene/sceneManager.hpp"
#include "litl-engine/scene/sceneView.hpp"
#include "litl-engine/tasks/taskManager.hpp"
#include "litl-engine/ecs/systems/activeMaterialSystem.hpp"
#include "litl-engine/ecs/systems/cullingSystem.hpp"
#include "litl-engine/ecs/systems/meshInstantiationSystem.hpp"
#include "litl-engine/ecs/systems/modelInstantiationSystem.hpp"
#include "litl-ecs/world.hpp"
#include "litl-platform/platform.hpp"
#include "litl-platform/window/window.hpp"
#include "litl-platform/input/input.hpp"

namespace litl::Internal
{
    void defaultConfigureServices(ServiceCollection& services)
    {
        services.addSingleton<Configuration>();
        services.addSingleton<FrameLimiter>();
        services.addSingleton<JobScheduler>();
        services.addSingleton<World>();
        services.addSingleton<Platform>();
        services.addSingleton<Window>();
        services.addSingleton<Input>();
        services.addSingleton<RenderManager>();
        services.addSingleton<ObjectPool>();
        services.addSingleton<MaterialManager>();
        services.addSingleton<TaskManager>();
        services.addSingleton<AssetManager>();
        services.addSingleton<SceneManager>();
        services.addSingleton<SceneView>();
        services.addSingleton<CameraManager>();
        services.addSingleton<ModelManager>();
        services.addSingleton<MaterialOverridesManager>();
        services.addSingleton<EngineCallbacks>();
        services.addSingleton<LightManager>();
        services.addSingleton<ShadowManager>();
    }

    void defaultConfigureSystems(SystemCollection& systems)
    {
        systems.addSystem<MeshInstantiationSystem>(SystemGroup::Startup);
        systems.addSystem<ModelInstantiationSystem>(SystemGroup::Startup);
        systems.addSystem<ModelSystem>(SystemGroup::Update);
        systems.addSystem<MaterialOverridesSystem>(SystemGroup::Update);
        systems.addSystem<ActiveMaterialSystem>(SystemGroup::PreRender);
        systems.addSystem<DirectionalLightSystem>(SystemGroup::LateUpdate);
        systems.addSystem<PointLightSystem>(SystemGroup::LateUpdate);
        systems.addSystem<CameraSettingsSystem>(SystemGroup::LateUpdate);
        systems.addSystem<ActiveVariableMaterialSystem>(SystemGroup::PreRender);
        systems.addSystem<PendingModelMaterialSystem>(SystemGroup::PreRender);
        systems.addSystem<CullingSystem>(SystemGroup::PreRender);
    }

    void defaultBootstrap(ServiceProvider& services, EntityCommands& commands)
    {

    }

    void nullConfigureServices(ServiceCollection& services)
    {
        // ... intentionally empty ...
    }

    void nullConfigureSystems(SystemCollection& systems)
    {
        // ... intentionally empty ...
    }

    void nullBootstrap(ServiceProvider& services, EntityCommands& commands)
    {
        // ... intentionally empty ...
    }
}