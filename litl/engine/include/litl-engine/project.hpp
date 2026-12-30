#ifndef LITL_ENGINE_PROJECT_H__
#define LITL_ENGINE_PROJECT_H__

#include <cstdint>
#include <filesystem>
#include <string>

#include "litl-core/api.hpp"

namespace litl
{
    /// <summary>
    /// A game that can be opened in the editor. Described by a JSON file (.litlproj) in the source folder of the game.
    /// Settings such as the window size are not in here, and come from GameModule::config instead.
    /// </summary>
    struct Project
    {
        /// <summary>
        /// The only version of the file format that can currently be read.
        /// </summary>
        static constexpr uint32_t FileVersion = 1u;

        /// <summary>
        /// Name of the project/game.
        /// </summary>
        std::string name{};

        /// <summary>
        /// Name of the game module, without a folder or extension.
        /// </summary>
        std::string moduleName{};

        /// <summary>
        /// Absolute path. Empty if the project has no assets of its own.
        /// </summary>
        std::filesystem::path assetFolder{};
    };

    /// <summary>
    /// Reads a project file. On failure this returns false and describes the problem in error, and the project is unchanged.
    /// </summary>
    [[nodiscard]] LITL_API bool loadProject(std::filesystem::path const& path, Project& project, std::string& error) noexcept;
}

#endif
