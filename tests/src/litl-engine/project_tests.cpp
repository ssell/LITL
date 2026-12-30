#include <filesystem>
#include <fstream>
#include <string_view>

#include "tests.hpp"
#include "litl-engine/project.hpp"

namespace litl::tests
{
    namespace
    {
        /// <summary>
        /// A temporary folder with a project file. The tests may run in several processes at once, so each test uses its own name.
        /// </summary>
        struct TestProject
        {
            std::filesystem::path folder;
            std::filesystem::path file;

            TestProject(std::string_view name, std::string_view json)
                : folder(std::filesystem::current_path() / "project_tests" / name), file(folder / "test.litlproj")
            {
                std::filesystem::create_directories(folder / "assets");
                std::ofstream{ file, std::ios::binary } << json;
            }

            ~TestProject()
            {
                std::error_code error{};
                std::filesystem::remove_all(folder, error);
            }
        };

        /// <summary>
        /// Loads a project that is expected to fail, and returns the error.
        /// </summary>
        [[nodiscard]] std::string getLoadError(std::string_view name, std::string_view json)
        {
            const TestProject testProject{ name, json };
            Project project{ .name = "Unchanged" };
            std::string error{};

            REQUIRE(!loadProject(testProject.file, project, error));
            REQUIRE(project.name == "Unchanged");
            return error;
        }
    }

    LITL_TEST_CASE("Load project", "[engine::project]")
    {
        const TestProject testProject{ "load", R"({ "version": 1, "name": "Test", "module": "test", "assets": "assets" })" };
        Project project{};
        std::string error{};

        // A relative path to the file must still result in an absolute asset folder.
        const bool loaded = loadProject(std::filesystem::relative(testProject.file), project, error);

        INFO(error);
        REQUIRE(loaded);
        REQUIRE(project.name == "Test");
        REQUIRE(project.moduleName == "test");
        REQUIRE(project.assetFolder.is_absolute());
        REQUIRE(std::filesystem::equivalent(project.assetFolder, testProject.folder / "assets"));
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Load project without assets", "[engine::project]")
    {
        const TestProject testProject{ "without-assets", R"({ "version": 1, "name": "Test", "module": "test" })" };
        Project project{};
        std::string error{};

        REQUIRE(loadProject(testProject.file, project, error));
        REQUIRE(project.assetFolder.empty());
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Load sample projects", "[engine::project]")
    {
        for (std::string const name : { "boids", "playground" })
        {
            Project project{};
            std::string error{};

            const bool loaded = loadProject(LITL_TESTS_SOURCE_FOLDER "/samples/" + name + "/" + name + ".litlproj", project, error);

            INFO(error);
            REQUIRE(loaded);
            REQUIRE(project.moduleName == name);
        }
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Refuse invalid project", "[engine::project]")
    {
        Project project{};
        std::string error{};

        REQUIRE(!loadProject("does-not-exist.litlproj", project, error));
        REQUIRE(error.contains("does-not-exist.litlproj"));

        REQUIRE(getLoadError("empty", "").contains("not valid JSON"));
        REQUIRE(getLoadError("broken", R"({ "version": 1, "name": )").contains("not valid JSON"));
        REQUIRE(getLoadError("no-version", R"({ "name": "Test", "module": "test" })").contains("no \"version\""));
        REQUIRE(getLoadError("no-name", R"({ "version": 1, "module": "test" })").contains("no \"name\""));
        REQUIRE(getLoadError("no-module", R"({ "version": 1, "name": "Test" })").contains("\"module\""));
        REQUIRE(getLoadError("module-path", R"({ "version": 1, "name": "Test", "module": "bin/test" })").contains("\"module\""));
        REQUIRE(getLoadError("module-extension", R"({ "version": 1, "name": "Test", "module": "test.DLL" })").contains("\"module\""));
        REQUIRE(getLoadError("missing-assets", R"({ "version": 1, "name": "Test", "module": "test", "assets": "missing" })").contains("does not exist"));

        // A misspelled member must not be silently ignored.
        REQUIRE(getLoadError("misspelled", R"({ "version": 1, "name": "Test", "module": "test", "asets": "assets" })").contains("asets"));

        // Whereas a newer file has to complain about its version, and not about the members that this version does not know.
        REQUIRE(getLoadError("newer", R"({ "version": 2, "name": "Test", "module": "test", "newMember": 1 })").contains("version 2"));
    } LITL_END_TEST_CASE
}
