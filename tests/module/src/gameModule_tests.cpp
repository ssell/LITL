#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

#include "tests.hpp"
#include "litl-ecs/component/component.hpp"
#include "litl-engine/gameModule.hpp"
#include "litl-engine/serialization/describedJson.hpp"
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

    LITL_TEST_CASE("Edit a component that only the game module knows", "[engine::gameModule]")
    {
        GameModule gameModule{};
        std::string error{};
        REQUIRE(loadGameModule(getModulePath("litl-test-module.dll"), gameModule, error));

        REQUIRE(ComponentDescriptor::find("litl::tests::HiddenComponent") == nullptr);
        gameModule.registerComponents();

        auto const* descriptor = ComponentDescriptor::find("litl::tests::HiddenComponent");
        REQUIRE(descriptor != nullptr);
        REQUIRE(descriptor->structType != nullptr);

        Field const* speed = descriptor->structType->findField("speed");
        REQUIRE(speed != nullptr);
        REQUIRE(speed->hints.unit == "m/s");

        const World world{};     // If not const, then addComponentImmediate treats the id as a component to add
        const Entity entity = world.createImmediate();
        REQUIRE(world.getRawComponent(entity, descriptor->id) == nullptr);

        world.addComponentImmediate(entity, descriptor->id);
        void* component = world.getRawComponent(entity, descriptor->id);
        REQUIRE(component != nullptr);

        // The default value comes from the constructor in the module. That float is the same type on both sides is not a given, see type_key__.
        REQUIRE(speed->get<float>(component) == 2.5f);
        REQUIRE(speed->set(component, 9.0f));
        REQUIRE(speed->get<float>(world.getRawComponent(entity, descriptor->id)) == 9.0f);
        REQUIRE(descriptor->structType->findField("before")->get<uint32_t>(component) == 1u);

        // To and from JSON, where the engine does not know the type either.
        std::vector<std::string> problems{};
        const auto json = writeDescribedJson(*descriptor->structType, component, problems);
        REQUIRE(json.contains("\"speed\": 9"));
        REQUIRE(readDescribedJson(*descriptor->structType, component, "{ \"before\": 3, \"speed\": 0.5 }", problems));
        REQUIRE(problems.empty());
        REQUIRE(speed->get<float>(component) == 0.5f);

        world.destroyImmediate(entity);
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
