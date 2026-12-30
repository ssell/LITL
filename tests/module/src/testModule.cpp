#include "litl-engine/gameModule.hpp"
#include "testModule.hpp"

using namespace litl;
using namespace litl::tests;

static void configureSystems(SystemCollection& systems)
{
    systems.addSystem<ModuleSystem>(SystemGroup::Update);
}

#if defined(LITL_TEST_MODULE_OUTDATED)

LITL_GAME_MODULE_EXPORT GameModuleBuildInfo const* litlGetGameModuleBuildInfo()
{
    static constexpr auto outdated = []()
        {
            auto info = CurrentBuildInfo;
            info.headersHash++;
            return info;
        }();

    return &outdated;
}

LITL_GAME_MODULE_EXPORT void litlGetGameModule(GameModule& gameModule)

#else

LITL_GAME_MODULE(gameModule)

#endif
{
    gameModule = GameModule{
        .config = Configuration{ .platform {.window = { .title = "Test Module" } } },
        .registerComponents = registerComponents<ModuleComponent>,
        .configureSystems = configureSystems
    };
}

LITL_GAME_MODULE_EXPORT void litlTestGetModuleIds(ModuleIds& ids)
{
    ids = getModuleIds();
}
