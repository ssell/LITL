#include <span>

#include "litl-core/authority.hpp"
#include "litl-engine/bootstrap.hpp"
#include "litl-engine/engine.hpp"
#include "litl-engine/engineCallbacks.hpp"
#include "litl-engine/assets/assetManager.hpp"
#include "litl-engine/cameras/cameraManager.hpp"
#include "litl-engine/models/materialOverridesManager.hpp"
#include "litl-engine/models/modelManager.hpp"
#include "litl-engine/render/renderManager.hpp"
#include "litl-engine/lights/lightManager.hpp"
#include "litl-engine/lights/shadows/shadowManager.hpp"
#include "litl-engine/scene/sceneManager.hpp"
#include "litl-engine/tasks/taskManager.hpp"
#include "litl-engine/objects/material/materialManager.hpp"
#include "litl-platform/platform.hpp"

namespace litl
{
    struct EngineCallbacks::Impl final
    {
        std::shared_ptr<World> world{ nullptr };
        std::shared_ptr<Platform> platform{ nullptr };
        std::shared_ptr<AssetManager> assetManager{ nullptr };
        std::shared_ptr<RenderManager> renderManager{ nullptr };
        std::shared_ptr<LightManager> lightManager{ nullptr };
        std::shared_ptr<ShadowManager> shadowManager{ nullptr };
        std::shared_ptr<SceneManager> sceneManager{ nullptr };
        std::shared_ptr<CameraManager> cameraManager{ nullptr };
        std::shared_ptr<ModelManager> modelManager{ nullptr };
        std::shared_ptr<MaterialOverridesManager> materialOverridesManager{ nullptr };
        std::shared_ptr<TaskManager> taskManager{ nullptr };
        std::shared_ptr<MaterialManager> materialManager{ nullptr };
        std::shared_ptr<FrameCallbacks> engineFrameCallbacks{ std::make_shared<FrameCallbacks>() };
        std::shared_ptr<InputCallbacks> engineInputCallbacks{ std::make_shared<InputCallbacks>() };
        std::shared_ptr<WindowCallbacks> engineWindowCallbacks{ std::make_shared<WindowCallbacks>() };
        std::shared_ptr<InputCallbacks> userInputCallbacks{ nullptr };
        std::shared_ptr<WindowCallbacks> userWindowCallbacks{ nullptr };

        void prepare(ServiceProvider& services) noexcept
        {
            world = services.get<World>();
            platform = services.get<Platform>();
            assetManager = services.get<AssetManager>();
            renderManager = services.get<RenderManager>();
            lightManager = services.get<LightManager>();
            shadowManager = services.get<ShadowManager>();
            sceneManager = services.get<SceneManager>();
            cameraManager = services.get<CameraManager>();
            modelManager = services.get<ModelManager>();
            materialOverridesManager = services.get<MaterialOverridesManager>();
            taskManager = services.get<TaskManager>();
            materialManager = services.get<MaterialManager>();

            LITL_FATAL_ASSERT_MSG((world != nullptr), "Failed to inject World into EngineCallbacks");
            LITL_FATAL_ASSERT_MSG((platform != nullptr), "Failed to inject Platform into EngineCallbacks");
            LITL_FATAL_ASSERT_MSG((assetManager != nullptr), "Failed to inject AssetManager into EngineCallbacks");
            LITL_FATAL_ASSERT_MSG((renderManager != nullptr), "Failed to inject RenderManager into EngineCallbacks");
            LITL_FATAL_ASSERT_MSG((lightManager != nullptr), "Failed to inject LightManager into EngineCallbacks");
            LITL_FATAL_ASSERT_MSG((shadowManager != nullptr), "Failed to inject ShadowManager into EngineCallbacks");
            LITL_FATAL_ASSERT_MSG((sceneManager != nullptr), "Failed to inject SceneManager into EngineCallbacks");
            LITL_FATAL_ASSERT_MSG((cameraManager != nullptr), "Failed to inject CameraManager into EngineCallbacks");
            LITL_FATAL_ASSERT_MSG((modelManager != nullptr), "Failed to inject ModelManager into EngineCallbacks");
            LITL_FATAL_ASSERT_MSG((materialOverridesManager != nullptr), "Failed to inject MaterialOverridesManager into EngineCallbacks");
            LITL_FATAL_ASSERT_MSG((taskManager != nullptr), "Failed to inject TaskManager into EngineCallbacks");
            LITL_FATAL_ASSERT_MSG((materialManager != nullptr), "Failed to inject MaterialManager into EngineCallbacks");
        }

        void setup(ServiceProvider& services, BootstrapCallbacks const& userCallbacks) noexcept
        {
            const auto userFrameCallbacks = (userCallbacks.frameCallbacks != nullptr) ? userCallbacks.frameCallbacks : std::make_shared<FrameCallbacks>();
            userInputCallbacks = (userCallbacks.inputCallbacks != nullptr) ? userCallbacks.inputCallbacks : std::make_shared<InputCallbacks>();
            userWindowCallbacks = (userCallbacks.windowCallbacks != nullptr) ? userCallbacks.windowCallbacks : std::make_shared<WindowCallbacks>();

            // ---------------------------------------------------------------------------------
            // Intraframe Sync Points
            // ---------------------------------------------------------------------------------

            engineFrameCallbacks->onSyncPoint = [this, userFrameCallbacks](ServiceProvider& services, SystemGroup group, std::span<EntityChange const> entityChanges)
                {
                    sceneManager->processEntityChanges({}, *world, entityChanges);
                    userFrameCallbacks->invokeSyncPoint(services, group, entityChanges);
                };

            // ---------------------------------------------------------------------------------
            // Frame Start
            // ---------------------------------------------------------------------------------

            engineFrameCallbacks->onFrameStart = [this, userFrameCallbacks](ServiceProvider& services, float dt)
                {
                    // The game is paused in edit mode, which includes all of its callbacks.
                    const bool isGamePaused = world->isEditMode();
                    const size_t callbackCount = isGamePaused ? 1u : 2u;            // Only those of the engine, or both
                    userFrameCallbacks->isPaused = isGamePaused;

                    auto* input = platform->getInput();

                    if (input != nullptr)
                    {
                        input->poll();

                        InputCallbacks* const inputCallbacks[]{ engineInputCallbacks.get(), userInputCallbacks.get() };
                        input->triggerCallbacks(services, std::span{ inputCallbacks, callbackCount });
                    }

                    auto* window = platform->getWindow();

                    if (window != nullptr)
                    {
                        engineWindowCallbacks->processDeferredCommands();
                        userWindowCallbacks->processDeferredCommands();

                        WindowCallbacks* const windowCallbacks[]{ engineWindowCallbacks.get(), userWindowCallbacks.get() };
                        window->triggerCallbacks(services, std::span{ windowCallbacks, callbackCount });
                    }

                    taskManager->update();
                    assetManager->onFrameStart();

                    auto* renderer = renderManager->getRenderer();

                    if (renderer != nullptr)
                    {
                        const auto frameData = renderer->getFrameData();
                        materialManager->onFrameStart({}, world->getFrame(), frameData.frameInFlightIndex);
                    }

                    userFrameCallbacks->invokeFrameStart(services, dt);
                };

            // ---------------------------------------------------------------------------------
            // Startup Group
            // ---------------------------------------------------------------------------------

            engineFrameCallbacks->onPreGroup[static_cast<uint32_t>(SystemGroup::Startup)] = [this, userFrameCallbacks](ServiceProvider& services, float dt, SystemGroup group)
                {
                    userFrameCallbacks->invokePreGroup(services, dt, group);
                };

            // ---------------------------------------------------------------------------------
            // Input Group
            // ---------------------------------------------------------------------------------

            engineFrameCallbacks->onPreGroup[static_cast<uint32_t>(SystemGroup::Input)] = [this, userFrameCallbacks](ServiceProvider& services, float dt, SystemGroup group)
                {
                    userFrameCallbacks->invokePreGroup(services, dt, group);
                };

            // ---------------------------------------------------------------------------------
            // Fixed Update Group
            // ---------------------------------------------------------------------------------

            engineFrameCallbacks->onPreGroup[static_cast<uint32_t>(SystemGroup::FixedUpdate)] = [this, userFrameCallbacks](ServiceProvider& services, float dt, SystemGroup group)
                {
                    userFrameCallbacks->invokePreGroup(services, dt, group);
                };

            // ---------------------------------------------------------------------------------
            // Update Group
            // ---------------------------------------------------------------------------------

            engineFrameCallbacks->onPreGroup[static_cast<uint32_t>(SystemGroup::Update)] = [this, userFrameCallbacks](ServiceProvider& services, float dt, SystemGroup group)
                {
                    userFrameCallbacks->invokePreGroup(services, dt, group);
                };

            // ---------------------------------------------------------------------------------
            // Late Update Group
            // ---------------------------------------------------------------------------------

            engineFrameCallbacks->onPreGroup[static_cast<uint32_t>(SystemGroup::LateUpdate)] = [this, userFrameCallbacks](ServiceProvider& services, float dt, SystemGroup group)
                {
                    modelManager->onPreLateUpdate({});
                    userFrameCallbacks->invokePreGroup(services, dt, group);
                };

            // ---------------------------------------------------------------------------------
            // Pre-Render Group
            // ---------------------------------------------------------------------------------

            engineFrameCallbacks->onPreGroup[static_cast<uint32_t>(SystemGroup::PreRender)] = [this, userFrameCallbacks](ServiceProvider& services, float dt, SystemGroup group)
                {
                    auto* renderer = renderManager->getRenderer();

                    if (renderer == nullptr)
                    {
                        return;
                    }

                    const auto frameData = renderer->getFrameData();

                    cameraManager->onPreRender({});
                    sceneManager->onPreRender({}, *world);
                    lightManager->onPreRender({}, frameData.framesInFlight, frameData.frameInFlightIndex);
                    shadowManager->onPreRender({}, frameData);
                    materialOverridesManager->onPreRender({});
                    materialManager->onPreRender({});
                    userFrameCallbacks->invokePreGroup(services, dt, group);
                };

            // ---------------------------------------------------------------------------------
            // Render
            // ---------------------------------------------------------------------------------

            engineFrameCallbacks->onRender = [this, userFrameCallbacks](ServiceProvider& services, float dt)
                {
                    renderManager->onRender({}, dt);
                    userFrameCallbacks->invokeRender(services, dt);
                };

            // ---------------------------------------------------------------------------------
            // Post-Render Group
            // ---------------------------------------------------------------------------------

            engineFrameCallbacks->onPreGroup[static_cast<uint32_t>(SystemGroup::PostRender)] = [this, userFrameCallbacks](ServiceProvider& services, float dt, SystemGroup group)
                {
                    userFrameCallbacks->invokePreGroup(services, dt, group);
                };

            // ---------------------------------------------------------------------------------
            // Final Group
            // ---------------------------------------------------------------------------------

            engineFrameCallbacks->onPreGroup[static_cast<uint32_t>(SystemGroup::Final)] = [this, userFrameCallbacks](ServiceProvider& services, float dt, SystemGroup group)
                {
                    userFrameCallbacks->invokePreGroup(services, dt, group);
                };

            // ---------------------------------------------------------------------------------
            // Frame End
            // ---------------------------------------------------------------------------------

            engineFrameCallbacks->onFrameEnd = [this, userFrameCallbacks](ServiceProvider& services, float dt)
                {
                    userFrameCallbacks->invokeFrameEnd(services, dt);
                };

            // ---------------------------------------------------------------------------------
            // Input Events
            // ---------------------------------------------------------------------------------

            // ... none at the moment ...

            // ---------------------------------------------------------------------------------
            // Window Events
            // ---------------------------------------------------------------------------------

            // ... none at the moment ...
        }
    };

    EngineCallbacks::EngineCallbacks()
    {
        // ... needed as we use an ImplPtr which invokes this ...
    }

    EngineCallbacks::~EngineCallbacks()
    {
        // ... needed as we use an ImplPtr which invokes this ...
    }

    void EngineCallbacks::setup(Authority<Engine> authority, ServiceProvider& services, BootstrapCallbacks const& userCallbacks) noexcept
    {
        m_impl->setup(services, userCallbacks);
    }
    
    void EngineCallbacks::prepare(Authority<Engine> auth, ServiceProvider& services) noexcept
    {
        m_impl->prepare(services);
    }

    std::shared_ptr<FrameCallbacks> EngineCallbacks::getFrameCallbacks() noexcept
    {
        return m_impl->engineFrameCallbacks;
    }

    std::shared_ptr<InputCallbacks> EngineCallbacks::getInputCallbacks() noexcept
    {
        return m_impl->engineInputCallbacks;
    }

    std::shared_ptr<WindowCallbacks> EngineCallbacks::getWindowCallbacks() noexcept
    {
        return m_impl->engineWindowCallbacks;
    }
}