#ifndef LITL_ENGINE_H__
#define LITL_ENGINE_H__

#include <memory>

#include "litl-core/api.hpp"
#include "litl-engine/config.hpp"
#include "litl-engine/bootstrap.hpp"


namespace litl
{
    struct GameModule;

    class Engine final
    {
    public:

        LITL_API explicit Engine(EngineSetupFunctions setup = DefaultEngineSetup);
        LITL_API ~Engine();

        Engine(Engine&&) = delete;
        Engine(Engine const&) = delete;
        Engine& operator=(Engine&&) = delete;
        Engine& operator=(Engine const&) = delete;

        /// <summary>
        /// Sets up the engine to run a game that is described by a GameModule.
        /// </summary>
        LITL_API void setup(GameModule const& gameModule) noexcept;
        LITL_API void setup(Configuration config, ConfigureServicesFunc servicesFunc, ConfigureSystemsFunc systemsFunc, ConfigureCallbacksFunc callbacksFunc, BootstrapFunc bootstrapFunc) noexcept;
        LITL_API bool start() noexcept;
        LITL_API void shutdown() noexcept;

        /// <summary>
        /// The services of the engine and the game, or null before setup.
        /// Only start creates the platform, window, input and renderer, so what depends on those can not be used before then.
        /// </summary>
        [[nodiscard]] LITL_API ServiceProvider* getServices() const noexcept;

    protected:

    private:

        bool createPlatform() noexcept;
        void run() noexcept;
        void update() noexcept;

        struct Impl;
        std::unique_ptr<Impl> m_pImpl;
    };
}

#endif