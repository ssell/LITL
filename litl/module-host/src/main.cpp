#include <cstdio>
#include <filesystem>
#include <system_error>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

#include "litl-engine/engine.hpp"
#include "litl-engine/gameModule.hpp"

/// <summary>
/// Loads the game module (DLL) given on the command line, and runs it.
/// Run this from the folder that has the assets of the game, as asset paths are relative to the working directory.
/// </summary>
int main(int argc, char** argv)
{
    if (argc != 2)
    {
        std::fprintf(stderr, "Usage: litl-module-host <game module>.dll\n");
        return 1;
    }

    std::error_code error{};
    const auto modulePath = std::filesystem::absolute(argv[1], error);

    if (error)
    {
        std::fprintf(stderr, "Invalid path '%s'.\n", argv[1]);
        return 1;
    }

    // There is intentionally no FreeLibrary. Systems, services, components, and callbacks all point to code in the module, and some of them outlive the Engine below.
    const HMODULE moduleHandle = LoadLibraryW(modulePath.c_str());

    if (moduleHandle == nullptr)
    {
        std::fprintf(stderr, "Failed to load '%s'. Error %lu.\n", argv[1], GetLastError());
        return 1;
    }

    const auto getGameModule = reinterpret_cast<litl::GetGameModuleFunc>(GetProcAddress(moduleHandle, litl::GetGameModuleFuncName));

    if (getGameModule == nullptr)
    {
        std::fprintf(stderr, "'%s' is not a game module. It does not export '%s'.\n", argv[1], litl::GetGameModuleFuncName);
        return 1;
    }

    litl::GameModule gameModule{};
    getGameModule(gameModule);

    litl::Engine engine{};
    engine.setup(gameModule.config, gameModule.configureServices, gameModule.configureSystems, gameModule.configureCallbacks, gameModule.bootstrap);

    const bool started = engine.start();
    engine.shutdown();

    return started ? 0 : 1;
}
