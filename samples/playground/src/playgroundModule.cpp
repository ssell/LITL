#include "litl-engine/cameras/cameraSettings.hpp"
#include "litl-engine/ecs/components/name.hpp"
#include "litl-engine/gameModule.hpp"
#include "litl-engine/lights/directional/directionalLight.hpp"
#include "litl-engine/lights/point/pointLight.hpp"
#include "litl-engine/models/model.hpp"
#include "litl-engine/startup.hpp"
#include "orbit.hpp"

namespace litl::samples
{
    namespace
    {
        /// <summary>
        /// The scene is lit like dusk. Lights are in physical units, so next to a daylight sun the lamps would not be visible at all.
        /// </summary>
        constexpr float DuskLux = 8.0f;
        constexpr float DuskEV100 = 1.5f;
        constexpr color DuskAmbientColor{ 0.25f, 0.3f, 0.45f, 1.0f };       // Nits
        constexpr color DuskSkyColor{ 0.03f, 0.04f, 0.09f };                // Not affected by the exposure

        /// <summary>
        /// Creates an entity with one of the engine models. They all share the same material, but each has its own values in it.
        /// </summary>
        DeferredEntity createModel(EntityCommands& commands, AssetManager& assets, std::string_view name, std::string_view model, Transform const& transform, color tint, float roughness, float metallic) noexcept
        {
            const auto pendingModel = createModelInstance(model, "litl/materials/lit", assets);
            auto* materialAsset = assets.getMaterial("litl/materials/lit");

            if ((materialAsset != nullptr) && (materialAsset->material != nullptr))
            {
                materialAsset->material->setColor("tint"_sid, tint, pendingModel.fallbackMaterialSlot);
                materialAsset->material->setFloat("roughnessFactor"_sid, roughness, pendingModel.fallbackMaterialSlot);
                materialAsset->material->setFloat("metallicFactor"_sid, metallic, pendingModel.fallbackMaterialSlot);
            }

            const auto entity = commands.createEntity();
            commands.addComponent<Name>(entity, Name{ name });
            commands.addComponent<Transform>(entity, transform);
            commands.addComponent<PendingModelInstance>(entity, pendingModel);
            commands.addComponent<LocalBounds>(entity);

            return entity;
        }

        /// <summary>
        /// Creates a point light with a small glowing sphere, as a light itself is not visible.
        /// </summary>
        DeferredEntity createLamp(EntityCommands& commands, AssetManager& assets, std::string_view name, vec3 position, color lightColor, float candela) noexcept
        {
            // The light is inside of the sphere. This is small enough to be closer than PointShadowNearPlane, so that the sphere does not block it.
            constexpr float diameter = 0.09f;
            constexpr float glowNits = 10.0f;

            const auto pendingModel = createModelInstance("litl/models/sphere", "litl/materials/lit", assets);
            auto* materialAsset = assets.getMaterial("litl/materials/lit");

            if ((materialAsset != nullptr) && (materialAsset->material != nullptr))
            {
                materialAsset->material->setColor("emissiveColor"_sid, lightColor, pendingModel.fallbackMaterialSlot);
                materialAsset->material->setFloat("emissiveStrength"_sid, glowNits, pendingModel.fallbackMaterialSlot);
            }

            const auto entity = commands.createEntity();
            commands.addComponent<Name>(entity, Name{ name });
            commands.addComponent<Transform>(entity, Transform::create(position, quat::identity(), diameter));
            commands.addComponent<PointLight>(entity, PointLight{ .color = lightColor, .intensity = candela, .range = 12.0f, .castsShadows = true });
            commands.addComponent<PendingModelInstance>(entity, pendingModel);
            commands.addComponent<LocalBounds>(entity);

            return entity;
        }

        void createCamera(EntityCommands& commands) noexcept
        {
            constexpr vec3 position{ 0.0f, 3.5f, -8.0f };
            constexpr vec3 target{ 0.0f, 0.6f, 0.0f };

            auto postProcess = DefaultPostProcessACES;
            postProcess.ev100 = DuskEV100;

            const auto entity = commands.createEntity();
            commands.addComponent<Name>(entity, Name{ "Main Camera" });
            commands.addComponent<Transform>(entity, Transform::create(position, quat::lookRotation((target - position).normalizedSafe(), vec3::up())));
            commands.addComponent<CameraSettings>(entity, CameraSettings{
                .isMainCamera = true,
                .clearColor = DuskSkyColor,
                .deferred = true,
                .ssao = true,
                .bloom = true,
                .taa = true,
                .shadows = { .enabled = true, .cascadeCount = 4u },
                .overridesPostProcess = true,
                .postProcess = postProcess
            });
        }

        void configureSystems(SystemCollection& systems)
        {
            systems.addSystem<OrbitSystem>(SystemGroup::Update);
        }

        /// <summary>
        /// Todo (v0.6 step 4e): replace with a scene file.
        /// </summary>
        void bootstrap(ServiceProvider& services, EntityCommands& commands)
        {
            auto assets = services.get<AssetManager>();

            createCamera(commands);

            // Lights
            services.get<LightManager>()->setAmbientColor(DuskAmbientColor);

            const auto sun = commands.createEntity();
            commands.addComponent<Name>(sun, Name{ "Sun" });
            commands.addComponent<Transform>(sun, Transform::create(vec3::zero(), quat::fromEuler(35.0f, 50.0f, 0.0f)));
            commands.addComponent<DirectionalLight>(sun, DirectionalLight{ .color = color{ 1.0f, 0.75f, 0.6f }, .intensity = DuskLux, .castsShadows = true });

            createLamp(commands, *assets, "Warm Lamp", vec3{ -3.2f, 1.4f, -1.2f }, color{ 1.0f, 0.6f, 0.25f }, 30.0f);
            createLamp(commands, *assets, "Cool Lamp", vec3{ 3.4f, 1.8f, 0.8f }, color{ 0.35f, 0.6f, 1.0f }, 30.0f);

            const Orbit orbit{ .center = vec3{ 0.0f, 2.2f, 0.0f }, .radius = 1.8f, .speed = 0.8f };
            const auto orbitingLamp = createLamp(commands, *assets, "Orbiting Lamp", orbit.getPosition(), color{ 1.0f, 0.85f, 0.6f }, 20.0f);
            commands.addComponent<Orbit>(orbitingLamp, orbit);

            // The floor is the top of a large cube, as the engine does not apply NonUniformScale yet.
            constexpr float floorSize = 40.0f;
            createModel(commands, *assets, "Floor", "litl/models/cube", Transform::create(vec3{ 0.0f, floorSize * -0.5f, 0.0f }, quat::identity(), floorSize), color{ 0.5f, 0.5f, 0.5f }, 0.9f, 0.0f);

            // Objects. The ball is a child of the pedestal, so its position and scale are relative to it.
            createModel(commands, *assets, "Red Cube", "litl/models/cube", Transform::create(vec3{ -2.2f, 0.5f, 0.9f }, quat::fromEuler(0.0f, 30.0f, 0.0f)), color{ 0.8f, 0.15f, 0.1f }, 0.7f, 0.0f);
            createModel(commands, *assets, "Green Cube", "litl/models/cube", Transform::create(vec3{ 2.3f, 0.35f, -1.4f }, quat::fromEuler(0.0f, -20.0f, 0.0f), 0.7f), color{ 0.15f, 0.55f, 0.2f }, 0.5f, 0.0f);
            createModel(commands, *assets, "Blue Sphere", "litl/models/sphere", Transform::create(vec3{ -1.3f, 0.4f, -1.8f }, quat::identity(), 0.8f), color{ 0.1f, 0.3f, 0.8f }, 0.25f, 0.0f);
            createModel(commands, *assets, "Gold Sphere", "litl/models/sphere", Transform::create(vec3{ 2.0f, 0.6f, 1.6f }, quat::identity(), 1.2f), color{ 1.0f, 0.75f, 0.35f }, 0.35f, 1.0f);

            const auto pedestal = createModel(commands, *assets, "Pedestal", "litl/models/cube", Transform::create(vec3{ 0.0f, 0.5f, 0.4f }), color{ 0.75f, 0.75f, 0.75f }, 0.8f, 0.0f);
            const auto ball = createModel(commands, *assets, "Ball", "litl/models/sphere", Transform::create(vec3{ 0.0f, 0.8f, 0.0f }, quat::identity(), 0.6f), color{ 0.85f, 0.85f, 0.85f }, 0.15f, 0.0f);
            commands.setParent(ball, pedestal);

            // The only one so far that uses the Model component. The others need their own material values, which it can not have yet.
            const auto plainCube = commands.createEntity();
            commands.addComponent<Name>(plainCube, Name{ "Plain Cube" });
            commands.addComponent<Transform>(plainCube, Transform::create(vec3{ 0.6f, 0.3f, -2.6f }, quat::fromEuler(0.0f, 15.0f, 0.0f), 0.6f));
            commands.addComponent<Model>(plainCube, Model{ .model = "litl/models/cube", .fallbackMaterial = "litl/materials/lit" });
        }
    }
}

/// <summary>
/// Describes the game to whichever program runs it: the program in main.cpp, or the editor.
/// </summary>
LITL_GAME_MODULE(gameModule)
{
    gameModule = litl::GameModule{
        .config = litl::Configuration{
            .platform = { .window = { .title = "LITL - Playground Sample" } }
        },
        .registerComponents = litl::registerComponents<litl::samples::Orbit>,
        .configureSystems = litl::samples::configureSystems,
        .bootstrap = litl::samples::bootstrap
    };
}
