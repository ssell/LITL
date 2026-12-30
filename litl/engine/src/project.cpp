#include <format>
#include <fstream>
#include <glaze/json.hpp>
#include <iterator>
#include <system_error>
#include <utility>

#include "litl-core/string.hpp"
#include "litl-engine/project.hpp"

namespace litl
{
    // Not in an anonymous namespace, as glaze needs external linkage to get the names of the members.
    namespace project_detail
    {
        struct ProjectFileVersion
        {
            uint32_t version{ 0u };
        };

        struct ProjectFile
        {
            uint32_t version{ 0u };
            std::string name;
            std::string module;
            std::string assets;
        };
    }

    namespace
    {
        [[nodiscard]] std::filesystem::path pathFromUtf8(std::string const& utf8)
        {
            return std::filesystem::path{ std::u8string{ utf8.begin(), utf8.end() } };
        }

        [[nodiscard]] bool isModuleName(std::string const& name)
        {
            return !name.empty() && (name.find_first_of("/\\:") == std::string::npos) && !toLowercase(name).ends_with(".dll");
        }
    }

    bool loadProject(std::filesystem::path const& path, Project& project, std::string& error) noexcept
    {
        const auto fileName = path.filename().string();
        std::ifstream stream{ path, std::ios::binary };

        if (!stream.is_open())
        {
            error = std::format("Failed to open project '{}'. Does the file exist?", path.string());
            return false;
        }

        const std::string json{ std::istreambuf_iterator<char>{ stream }, std::istreambuf_iterator<char>{} };

        // On its own first. Otherwise a file from a newer version would fail with a confusing error about one of its new members.
        project_detail::ProjectFileVersion fileVersion{};

        if (const auto result = glz::read<glz::opts{ .error_on_unknown_keys = false }>(fileVersion, json))
        {
            error = std::format("Project '{}' is not valid JSON: {}", fileName, glz::format_error(result, json));
            return false;
        }

        if (fileVersion.version != Project::FileVersion)
        {
            error = (fileVersion.version == 0u) ?
                std::format("Project '{}' has no \"version\". The current version is {}.", fileName, Project::FileVersion) :
                std::format("Project '{}' has version {}, but only version {} is supported.", fileName, fileVersion.version, Project::FileVersion);
            return false;
        }

        project_detail::ProjectFile file{};

        if (const auto result = glz::read_json(file, json))
        {
            error = std::format("Project '{}' is invalid: {}", fileName, glz::format_error(result, json));
            return false;
        }

        if (file.name.empty())
        {
            error = std::format("Project '{}' has no \"name\".", fileName);
            return false;
        }

        if (!isModuleName(file.module))
        {
            error = std::format("Project '{}' needs a \"module\" that is the name of its game module, without a folder or extension. It is '{}'.", fileName, file.module);
            return false;
        }

        std::filesystem::path assetFolder{};

        if (!file.assets.empty())
        {
            std::error_code pathError{};
            assetFolder = (std::filesystem::absolute(path, pathError).parent_path() / pathFromUtf8(file.assets)).lexically_normal();

            if (pathError || !std::filesystem::is_directory(assetFolder, pathError))
            {
                error = std::format("The asset folder '{}' of project '{}' does not exist.", assetFolder.string(), fileName);
                return false;
            }
        }

        project = Project{
            .name = std::move(file.name),
            .moduleName = std::move(file.module),
            .assetFolder = std::move(assetFolder)
        };

        return true;
    }
}
