#ifndef LITL_ENGINE_MODELS_MODEL_MATERIALS_H__
#define LITL_ENGINE_MODELS_MODEL_MATERIALS_H__

#include <cstdint>
#include <vector>

#include "litl-core/api.hpp"

namespace litl
{
    class AssetManager;
    struct ModelAsset;

    /// <summary>
    /// Returns which material is used for a part of a model: an index into ModelAsset::materialAssetHandles, or MaterialOverrides::Fallback.
    /// </summary>
    /// <param name="nodeIndex">See ModelPart.</param>
    /// <param name="bindingIndex">The index into the MaterialBindings of the part. 0 if it only has a MaterialRef.</param>
    [[nodiscard]] uint32_t findModelMaterial(ModelAsset const& model, uint32_t nodeIndex, uint32_t bindingIndex, AssetManager& assetManager) noexcept;

    /// <summary>
    /// Returns each material that is used by the meshes of the model once, sorted. This is the same kind of index as above, so the fallback is last.
    /// The model must be in memory.
    /// </summary>
    [[nodiscard]] LITL_API std::vector<uint32_t> getUsedModelMaterials(ModelAsset const& model, AssetManager& assetManager) noexcept;
}

#endif
