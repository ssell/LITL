#ifndef LITL_ENGINE_GAME_MODULE_H__
#define LITL_ENGINE_GAME_MODULE_H__

#include "litl-engine/bootstrap.hpp"
#include "litl-engine/config.hpp"

#if defined(_WIN32)
#define LITL_GAME_MODULE_EXPORT extern "C" __declspec(dllexport)
#else
#define LITL_GAME_MODULE_EXPORT extern "C" __attribute__((visibility("default")))
#endif

namespace litl
{
    /// <summary>
    /// Everything that Engine::setup needs to run a game. Filled in by the game, which may be in a DLL.
    /// 
    /// This passes standard library types between modules, so the game has to be built with the same compiler, settings, and configuration as the engine.
    /// </summary>
    struct GameModule
    {
        Configuration config{};
        ConfigureServicesFunc configureServices{ nullptr };
        ConfigureSystemsFunc configureSystems{ nullptr };
        ConfigureCallbacksFunc configureCallbacks{ nullptr };
        BootstrapFunc bootstrap{ nullptr };
    };

    /// <summary>
    /// The one function that a game module exports:
    /// 
    ///     LITL_GAME_MODULE_EXPORT void litlGetGameModule(litl::GameModule& gameModule) { ... }
    /// 
    /// It has C linkage so that its name is not decorated, and can be looked up in the DLL.
    /// </summary>
    using GetGameModuleFunc = void(*)(GameModule& gameModule);

    constexpr char const* GetGameModuleFuncName = "litlGetGameModule";
}

#endif
