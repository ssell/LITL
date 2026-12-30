#include <cstdio>
#include <string>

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

    litl::GameModule gameModule{};
    std::string error{};

    if (!litl::loadGameModule(argv[1], gameModule, error))
    {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }

    litl::Engine engine{};
    engine.setup(gameModule);

    const bool started = engine.start();
    engine.shutdown();

    return started ? 0 : 1;
}
