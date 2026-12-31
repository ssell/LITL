#include <cstdio>
#include <filesystem>
#include <string>

#include "litl-engine/constants.hpp"
#include "litl-engine/engine.hpp"
#include "litl-engine/gameModule.hpp"
#include "litl-engine/project.hpp"
#include "litl-engine/render/renderManager.hpp"
#include "litl-editor/editorUi.hpp"

// Last, as it defines near and far as macros
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

namespace
{
    /// <summary>
    /// The path of a file in the folder of the editor.
    /// </summary>
    [[nodiscard]] std::filesystem::path getPathNextToEditor(std::string const& fileName)
    {
        std::wstring editorPath(32768u, L'\0');       // the longest path that Windows allows
        editorPath.resize(GetModuleFileNameW(nullptr, editorPath.data(), static_cast<DWORD>(editorPath.size())));

        return std::filesystem::path{ editorPath }.replace_filename(fileName);
    }

    [[nodiscard]] std::string toUtf8(std::filesystem::path const& path)
    {
        const std::u8string text = path.u8string();
        return std::string{ text.begin(), text.end() };
    }
}

/// <summary>
/// Opens the project file given on the command line and runs it.
/// </summary>
int main(int argc, char** argv)
{
    if (argc != 2)
    {
        std::fprintf(stderr, "Usage: litl-editor <project>.litlproj\n");
        return 1;
    }

    litl::Project project{};
    litl::GameModule gameModule{};
    std::string error{};

    // The game modules are next to the editor, as each build of the editor can only use modules from the same build.
    if (!litl::loadProject(argv[1], project, error) || !litl::loadGameModule(getPathNextToEditor(project.moduleName + ".dll"), gameModule, error))
    {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }

    gameModule.config.assets.engineFolder = LITL_ENGINE_ASSETS_FOLDER;
    gameModule.config.assets.projectFolder = project.assetFolder;

    // The camera of the editor has shadows as well, and must not take them from the cameras of the game.
    gameModule.config.shadow.directionalLayers += litl::constants::MaxShadowCascades;

    // Todo (v0.6 step 4e): stop calling the bootstrap function, once the entities come from a scene file.
    litl::editor::EditorUi editorUi{ toUtf8(getPathNextToEditor("litl-editor.ini")) };          // Before the engine, as it has to outlive it
    litl::Engine engine{};
    engine.setup(gameModule);
    engine.getServices()->get<litl::RenderManager>()->setOverlayPass(&editorUi);

    const bool started = engine.start();
    engine.shutdown();

    return started ? 0 : 1;
}
