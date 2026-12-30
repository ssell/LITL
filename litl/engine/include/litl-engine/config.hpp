#ifndef LITL_ENGINE_CONFIG_H__
#define LITL_ENGINE_CONFIG_H__

#include <cstdint>
#include <filesystem>

#include "litl-core/api.hpp"
#include "litl-renderer/rendererConfiguration.hpp"
#include "litl-engine/render/postProcessSettings.hpp"
#include "litl-engine/scene/sceneConfiguration.hpp"
#include "litl-engine/lights/shadows/shadowConfiguration.hpp"
#include "litl-platform/platformConfiguration.hpp"
#include "litl-platform/input/inputConfiguration.hpp"

namespace litl
{
    class Engine;

    struct EngineConfiguration
    {
        static constexpr uint32_t MinFixedFps = 1u;
        static constexpr uint32_t MaxFixedFps = 1000u;
        static constexpr uint32_t MinTicksPerSecond = 1u;
        static constexpr uint32_t MaxTicksPerSecond = 1000u;
        static constexpr uint32_t MinTaskThreadCount = 1u;
        static constexpr uint32_t MaxTaskThreadCount = 10u;

        /// <summary>
        /// The maximum number of frames rendered per second. On the range [MinFixedFps, MaxFixedFps].
        /// </summary>
        uint32_t framesPerSecond{ 120u };

        /// <summary>
        /// The number of fixed update ticks per second. On the range [MinTicksPerSecond, MaxTicksPerSecond].
        /// </summary>
        uint32_t ticksPerSecond{ 50u };

        /// <summary>
        /// The number of threads available in the Task thread pool. Must be on the range [MinTaskThreadCount, MaxTaskThreadCount].
        /// </summary>
        uint32_t taskThreadCount{ 2u };

        /// <summary>
        /// The post process settings of every camera that does not have its own. See CameraDescriptor::postProcess.
        /// </summary>
        PostProcessSettings postProcess{};

        /// <summary>
        /// How often, in seconds, to log the average GPU time of each render pass. 0 disables the log.
        /// The timings themselves are always available from Renderer::getGpuTimings.
        /// </summary>
        float gpuTimingLogIntervalSeconds{ 0.0f };

        LITL_API void sanitize() noexcept;
    };

    /// <summary>
    /// The folders that assets are loaded from. Relative paths are relative to the working directory.
    /// </summary>
    struct AssetConfiguration
    {
        /// <summary>
        /// The folder that has the "litl/" folder of engine-provided assets.
        /// By default this also has the assets of the game, which the build copied into the same folder.
        /// </summary>
        std::filesystem::path engineFolder{ "assets" };

        /// <summary>
        /// The folder that has the assets of the game, if they are not in the engine folder. May not have a "litl/" folder of its own.
        /// Set by the editor from the project file.
        /// </summary>
        std::filesystem::path projectFolder{};
    };

    struct Configuration
    {
        /// <summary>
        /// General engine settings.
        /// </summary>
        EngineConfiguration engine{};

        /// <summary>
        /// Platform specific settings.
        /// </summary>
        PlatformConfiguration platform{};

        /// <summary>
        /// Renderer specific settings.
        /// </summary>
        RendererConfiguration renderer{};

        /// <summary>
        /// Settings for the initial scene.
        /// </summary>
        SceneConfiguration scene{};

        /// <summary>
        /// Settings for shadows.
        /// </summary>
        ShadowConfiguration shadow{};

        /// <summary>
        /// Where to load assets from.
        /// </summary>
        AssetConfiguration assets{};

    private:

        friend class Engine;
        void set(Configuration& other) noexcept;
        void sanitize() noexcept;
    };
}

#endif