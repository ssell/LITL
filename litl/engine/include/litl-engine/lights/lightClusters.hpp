#ifndef LITL_ENGINE_LIGHTS_CLUSTERS_H__
#define LITL_ENGINE_LIGHTS_CLUSTERS_H__

#include <cstddef>
#include <cstdint>

namespace litl
{
    /// <summary>
    /// The view frustum of a camera is divided into a grid of clusters: tiles on screen, and slices along the view depth.
    /// Each cluster has one bit per point light, which is set if the light can reach it. The shaders only evaluate those lights.
    /// 
    /// Must match clusters.slang.
    /// </summary>
    struct LightClusters
    {
        static constexpr uint32_t GridWidth = 16u;
        static constexpr uint32_t GridHeight = 9u;
        static constexpr uint32_t GridDepth = 24u;
        static constexpr uint32_t Count = GridWidth * GridHeight * GridDepth;

        /// <summary>
        /// Lights beyond this number are not part of the clusters. They still work, but every pixel has to evaluate them.
        /// </summary>
        static constexpr uint32_t MaxLights = 512u;
        static constexpr uint32_t WordsPerCluster = MaxLights / 32u;

        /// <summary>
        /// The size of the clusters of one view.
        /// </summary>
        static constexpr size_t Bytes = sizeof(uint32_t) * Count * WordsPerCluster;
    };

    static_assert(LightClusters::MaxLights % 32u == 0u);
}

#endif
