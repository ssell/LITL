#include "litl-core/reflection.hpp"
#include "litl-engine/gameModule.hpp"
#include "testModule.hpp"

namespace litl::tests
{
    /// <summary>
    /// Only defined here, so the test program can only use it by its name.
    /// </summary>
    struct HiddenComponent
    {
        uint32_t before{ 1u };
        float speed{ 2.5f };
    };
}

LITL_DESCRIBE(litl::tests::HiddenComponent,
    LITL_FIELD(before),
    LITL_FIELD(speed, { .unit = "m/s" }));

LITL_REGISTER_COMPONENT(litl::tests::HiddenComponent)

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
        .registerComponents = registerComponents<ModuleComponent, HiddenComponent>,
        .configureSystems = configureSystems
    };
}

LITL_GAME_MODULE_EXPORT void litlTestGetModuleIds(ModuleIds& ids)
{
    ids = getModuleIds();
}
