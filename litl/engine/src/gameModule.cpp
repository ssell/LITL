#include <format>
#include <system_error>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#endif

#include "litl-engine/gameModule.hpp"

namespace litl
{
    std::string describeBuildMismatch(GameModuleBuildInfo const& module, GameModuleBuildInfo const& engine) noexcept
    {
        if (module.size != engine.size)
        {
            // The other members may not even exist.
            return "\n  - it was built with a different version of LITL";
        }

        std::string mismatch{};

        const auto compare = [&mismatch](std::string_view name, uint32_t moduleValue, uint32_t engineValue)
            {
                if (moduleValue != engineValue)
                {
                    mismatch += std::format("\n  - {}: the module has {}, the engine has {}", name, moduleValue, engineValue);
                }
            };

        compare("Clang version", module.clangVersion, engine.clangVersion);
        compare("MSVC version", module.msvcVersion, engine.msvcVersion);
        compare("exceptions (_HAS_EXCEPTIONS)", module.exceptions, engine.exceptions);

        if (module.debugRuntime != engine.debugRuntime)
        {
            const auto getName = [](uint32_t debugRuntime) { return (debugRuntime != 0u) ? "Debug" : "Release"; };
            mismatch += std::format("\n  - the module is a {} build, the engine is a {} build", getName(module.debugRuntime), getName(engine.debugRuntime));
        }
        else
        {
            // Always differs between Debug and Release, so only of interest if those are the same.
            compare("_ITERATOR_DEBUG_LEVEL", module.iteratorDebugLevel, engine.iteratorDebugLevel);
        }

        if (module.sharedEngine != engine.sharedEngine)
        {
            mismatch += "\n  - only one of the two uses the engine as a DLL, so there would be two copies of it";
        }

        if (module.headersHash != engine.headersHash)
        {
            mismatch += "\n  - the engine headers have changed since the module was built";
        }

        return mismatch;
    }

    bool loadGameModule(std::filesystem::path const& path, GameModule& gameModule, std::string& error) noexcept
    {
#if defined(_WIN32) && defined(LITL_API_EXPORT)
        std::error_code pathError{};
        const auto absolutePath = std::filesystem::absolute(path, pathError);
        const auto name = path.filename().string();

        if (pathError)
        {
            error = std::format("Invalid game module path: {}", pathError.message());
            return false;
        }

        // Windows reports a missing module and a missing DLL that the module depends on as the same error.
        if (!std::filesystem::exists(absolutePath, pathError))
        {
            error = std::format("There is no '{}' in '{}'. Has it been built?", name, absolutePath.parent_path().string());
            return false;
        }

        // Without this Windows itself shows a dialog if the module needs an engine function that does not exist.
        DWORD previousErrorMode = 0u;
        SetThreadErrorMode(SEM_FAILCRITICALERRORS, &previousErrorMode);
        const HMODULE moduleHandle = LoadLibraryW(absolutePath.c_str());
        const DWORD loadError = GetLastError();
        SetThreadErrorMode(previousErrorMode, nullptr);

        if (moduleHandle == nullptr)
        {
            if (loadError == ERROR_PROC_NOT_FOUND)
            {
                error = std::format("'{}' uses functions that the engine does not have. Rebuild it against this engine.", name);
            }
            else
            {
                error = std::format("Failed to load '{}': {} (error {})", name, std::system_category().message(static_cast<int>(loadError)), loadError);
            }

            return false;
        }

        const auto getBuildInfo = reinterpret_cast<GetGameModuleBuildInfoFunc>(GetProcAddress(moduleHandle, GetGameModuleBuildInfoFuncName));
        const auto getGameModule = reinterpret_cast<GetGameModuleFunc>(GetProcAddress(moduleHandle, GetGameModuleFuncName));

        if ((getBuildInfo == nullptr) || (getGameModule == nullptr))
        {
            error = std::format("'{}' is not a game module. It has to define LITL_GAME_MODULE.", name);
            return false;
        }

        // Must come before getGameModule, as that already writes to a struct whose layout may differ.
        const auto mismatch = describeBuildMismatch(*getBuildInfo(), CurrentBuildInfo);

        if (!mismatch.empty())
        {
            error = std::format("'{}' does not match this engine and has to be rebuilt:{}", name, mismatch);
            return false;
        }

        getGameModule(gameModule);
        return true;
#else
        // The module would bring its own copy of the engine.
        error = std::format("Can not load '{}'. Game modules need the engine to be a DLL (LITL_BUILD_SHARED_ENGINE).", path.filename().string());
        return false;
#endif
    }
}
