#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

#include "tests.hpp"
#include "litl-ecs/component/component.hpp"
#include "litl-engine/gameModule.hpp"
#include "testModule.hpp"

namespace litl::tests
{
    namespace
    {
        /// <summary>
        /// The modules are next to this program, which does not have to be the working directory.
        /// </summary>
        [[nodiscard]] std::filesystem::path getModulePath(std::string_view name)
        {
            wchar_t programPath[MAX_PATH]{};
            GetModuleFileNameW(nullptr, programPath, MAX_PATH);
            return std::filesystem::path{ programPath }.replace_filename(name);
        }
    }

    LITL_TEST_CASE("Load game module", "[engine::gameModule]")
    {
        GameModule gameModule{};
        std::string error{};

        const bool loaded = loadGameModule(getModulePath("litl-test-module.dll"), gameModule, error);

        INFO(error);
        REQUIRE(loaded);
        REQUIRE(error.empty());
        REQUIRE(std::string_view{ gameModule.config.platform.window.title } == "Test Module");
        REQUIRE(gameModule.registerComponents != nullptr);
        REQUIRE(gameModule.configureSystems != nullptr);
        REQUIRE(gameModule.configureServices == nullptr);
        REQUIRE(gameModule.bootstrap == nullptr);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Game module has the same ids as the engine", "[engine::gameModule]")
    {
        GameModule gameModule{};
        std::string error{};
        REQUIRE(loadGameModule(getModulePath("litl-test-module.dll"), gameModule, error));

        const auto getIds = reinterpret_cast<GetModuleIdsFunc>(GetProcAddress(GetModuleHandleW(L"litl-test-module.dll"), "litlTestGetModuleIds"));
        REQUIRE(getIds != nullptr);

        // The module goes first, so these are ids that it created and that this program has to find.
        ModuleIds moduleIds{};
        getIds(moduleIds);

        REQUIRE(moduleIds == getModuleIds());
        REQUIRE(moduleIds.engineService != moduleIds.moduleService);
        REQUIRE(moduleIds.engineComponent != moduleIds.moduleComponent);

        // The same descriptor that the engine has, and not only an equal id.
        REQUIRE(ComponentDescriptor::get(static_cast<ComponentTypeId>(moduleIds.moduleComponent)) == ComponentDescriptor::get<ModuleComponent>());
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Refuse mismatched game module", "[engine::gameModule]")
    {
        GameModule gameModule{};
        gameModule.config.platform.window.title = "Unchanged";
        std::string error{};

        REQUIRE(!loadGameModule(getModulePath("litl-test-module-outdated.dll"), gameModule, error));
        REQUIRE(error.contains("litl-test-module-outdated.dll"));
        REQUIRE(error.contains("headers have changed"));
        REQUIRE(std::string_view{ gameModule.config.platform.window.title } == "Unchanged");
        REQUIRE(gameModule.registerComponents == nullptr);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Refuse DLL that is not a game module", "[engine::gameModule]")
    {
        GameModule gameModule{};
        std::string error{};

        REQUIRE(!loadGameModule(getModulePath("litl.dll"), gameModule, error));
        REQUIRE(error.contains("not a game module"));
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Refuse missing game module", "[engine::gameModule]")
    {
        GameModule gameModule{};
        std::string error{};

        REQUIRE(!loadGameModule(getModulePath("does-not-exist.dll"), gameModule, error));
        REQUIRE(error.contains("does-not-exist.dll"));
    } LITL_END_TEST_CASE
}
