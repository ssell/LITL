#include <algorithm>

#include "litl-engine/assets/assetManager.hpp"
#include "litl-engine/models/materialOverrides.hpp"
#include "litl-engine/models/modelMaterials.hpp"
#include "litl-import/model/intermediate/modelIntermediateData.hpp"

namespace litl
{
    uint32_t findModelMaterial(ModelAsset const& model, uint32_t nodeIndex, uint32_t bindingIndex, AssetManager& assetManager) noexcept
    {
        if (model.modelIntermediateData == nullptr)
        {
            return MaterialOverrides::Fallback;
        }

        const auto nodes = model.modelIntermediateData->getNodes();

        if ((nodeIndex >= nodes.size()) || (bindingIndex >= nodes[nodeIndex].materialIndices.size()))
        {
            return MaterialOverrides::Fallback;
        }

        const uint32_t materialIndex = nodes[nodeIndex].materialIndices[bindingIndex];

        if (materialIndex >= model.materialAssetHandles.size())
        {
            return MaterialOverrides::Fallback;
        }

        auto const* material = assetManager.getMaterial(model.materialAssetHandles[materialIndex]);
        const bool isValid = (material != nullptr) && (material->material != nullptr) && material->materialHandle.isValid();

        return isValid ? materialIndex : MaterialOverrides::Fallback;
    }

    std::vector<uint32_t> getUsedModelMaterials(ModelAsset const& model, AssetManager& assetManager) noexcept
    {
        std::vector<uint32_t> materials{};

        if (model.modelIntermediateData == nullptr)
        {
            return materials;
        }

        const auto nodes = model.modelIntermediateData->getNodes();

        for (uint32_t nodeIndex = 0u; nodeIndex < static_cast<uint32_t>(nodes.size()); ++nodeIndex)
        {
            if (nodes[nodeIndex].meshIndex >= model.meshAssetHandles.size())
            {
                continue;
            }

            const uint32_t bindingCount = (std::max)(static_cast<uint32_t>(nodes[nodeIndex].materialIndices.size()), 1u);

            for (uint32_t bindingIndex = 0u; bindingIndex < bindingCount; ++bindingIndex)
            {
                materials.push_back(findModelMaterial(model, nodeIndex, bindingIndex, assetManager));
            }
        }

        std::ranges::sort(materials);
        const auto duplicates = std::ranges::unique(materials);
        materials.erase(duplicates.begin(), duplicates.end());

        return materials;
    }
}
