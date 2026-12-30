#ifndef LITL_ENGINE_BOOTSTRAP_H__
#define LITL_ENGINE_BOOTSTRAP_H__

#include <memory>

#include "litl-core/api.hpp"
#include "litl-core/services/serviceCollection.hpp"
#include "litl-core/services/serviceProvider.hpp"
#include "litl-ecs/system/systemCollection.hpp"
#include "litl-ecs/frameCallbacks.hpp"
#include "litl-platform/input/inputCallbacks.hpp"
#include "litl-platform/window/windowCallbacks.hpp"

namespace litl
{
    /// <summary>
    /// The callbacks of the user, which are separate from those of the engine. Everything in here is gameplay.
    /// For input and window events the engine callbacks run first, and may consume the event.
    /// </summary>
    struct BootstrapCallbacks
    {
        std::shared_ptr<FrameCallbacks> frameCallbacks{ nullptr };
        std::shared_ptr<InputCallbacks> inputCallbacks{ nullptr };
        std::shared_ptr<WindowCallbacks> windowCallbacks{ nullptr };
    };

    /// <summary>
    /// Optional function provided to the Engine to allow the user to inject their custom services.
    /// </summary>
    using ConfigureServicesFunc = void(*)(ServiceCollection& services);

    /// <summary>
    /// Optional function provided to the Engine to allow the user to add their custom systems.
    /// </summary>
    using ConfigureSystemsFunc = void(*)(SystemCollection& systems);

    /// <summary>
    /// Optional function provided to the Engine to allow the user to add initial entities, etc. to the ECS world.
    /// </summary>
    using BootstrapFunc = void(*)(ServiceProvider& services, EntityCommands& commands);

    /// <summary>
    /// Optional function provided to the Engine to allow the user to add custom callbacks.
    /// </summary>
    using ConfigureCallbacksFunc = void(*)(BootstrapCallbacks& callbacks);

    namespace Internal
    {
        /// <summary>
        /// Adds all of the default services.
        /// </summary>
        /// <param name="services"></param>
        LITL_API void defaultConfigureServices(ServiceCollection& services);

        /// <summary>
        /// Adds all of the default systems.
        /// </summary>
        /// <param name="systems"></param>
        LITL_API void defaultConfigureSystems(SystemCollection& systems);

        /// <summary>
        /// Adds all of the default objects.
        /// </summary>
        /// <param name="services"></param>
        /// <param name="ecs"></param>
        LITL_API void defaultBootstrap(ServiceProvider& services, EntityCommands& commands);

        /// <summary>
        /// Adds no default services.
        /// </summary>
        /// <param name="services"></param>
        LITL_API void nullConfigureServices(ServiceCollection& services);

        /// <summary>
        /// Adds no default systems.
        /// </summary>
        /// <param name="systems"></param>
        LITL_API void nullConfigureSystems(SystemCollection& systems);

        /// <summary>
        /// Adds no default objects.
        /// </summary>
        /// <param name="services"></param>
        /// <param name="ecs"></param>
        LITL_API void nullBootstrap(ServiceProvider& services, EntityCommands& commands);
    }

    /// <summary>
    /// Collection of functions used by the engine during setup.
    /// The user provides their own versions which are run after these.
    /// </summary>
    struct EngineSetupFunctions
    {
        void (*configureServices)(ServiceCollection&);
        void (*configureSystems)(SystemCollection&);
        void (*bootstrap)(ServiceProvider&, EntityCommands&);
    };

    /// <summary>
    /// Setup routine that adds all of the default services, systems, and objects.
    /// </summary>
    const EngineSetupFunctions DefaultEngineSetup = {
        &Internal::defaultConfigureServices,
        &Internal::defaultConfigureSystems,
        &Internal::defaultBootstrap
    };

    /// <summary>
    /// Setup routine that adds no default services, systems, or objects.
    /// </summary>
    const EngineSetupFunctions NullEngineSetup = {
        &Internal::nullConfigureServices,
        &Internal::nullConfigureSystems,
        &Internal::nullBootstrap
    };
}

#endif