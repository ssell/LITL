#include "litl-engine/engine.hpp"
#include "litl-engine/gameModule.hpp"

// See boidsModule.cpp
extern "C" void litlGetGameModule(litl::GameModule& gameModule);

/// <summary>
/// Runs Boids as its own program.
/// </summary>
int main()
{
    litl::GameModule boids{};
    litlGetGameModule(boids);

    litl::Engine engine{};
    engine.setup(boids);

    engine.start();
    engine.shutdown();

    return 0;
}
