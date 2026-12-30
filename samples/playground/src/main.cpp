#include "litl-engine/engine.hpp"
#include "litl-engine/gameModule.hpp"

// See playgroundModule.cpp
extern "C" void litlGetGameModule(litl::GameModule& gameModule);

/// <summary>
/// Runs the playground as its own program, without the editor.
/// </summary>
int main()
{
    litl::GameModule playground{};
    litlGetGameModule(playground);

    litl::Engine engine{};
    engine.setup(playground);

    const bool started = engine.start();
    engine.shutdown();

    return started ? 0 : 1;
}
