#ifndef LITL_ASSETS_ASSET_MANAGER_H__
#define LITL_ASSETS_ASSET_MANAGER_H__

#include <coroutine>
#include <string>
#include <string_view>
#include <vector>

#include "litl-core/api.hpp"
#include "litl-core/authority.hpp"
#include "litl-core/impl.hpp"
#include "litl-core/stringId.hpp"
#include "litl-engine/assets/assetHandle.hpp"
#include "litl-engine/assets/assetType.hpp"
#include "litl-engine/assets/materialAsset.hpp"
#include "litl-engine/assets/meshAsset.hpp"
#include "litl-engine/assets/modelAsset.hpp"
#include "litl-engine/assets/shaderAsset.hpp"
#include "litl-engine/assets/textAsset.hpp"
#include "litl-engine/assets/textureAsset.hpp"
#include "litl-engine/ecs/components/materialRef.hpp"
#include "litl-engine/ecs/components/meshRef.hpp"
#include "litl-renderer/resources/textureChannel.hpp"

namespace litl
{
    namespace import
    {
        class MaterialIntermediateData;
    }

    class Engine;
    class ServiceProvider;
    struct GeoMesh;
    struct AwaitAssetDependencies;
    struct PendingModelInstance;

    struct PendingAssetDependency
    {
        std::coroutine_handle<> handle{};
        std::vector<Asset*> dependencies;
        Asset* dependent{ nullptr };
        uint32_t framesPending{ 0u };
    };

    class AssetManager final
    {
    public:

        LITL_API AssetManager();
        LITL_API ~AssetManager();

        AssetManager(AssetManager const&) = delete;
        AssetManager& operator=(AssetManager const&) = delete;

        void setup(Authority<Engine> auth, ServiceProvider& services) noexcept;
        void destroy(Authority<Engine> auth) noexcept;
        void registerAwaitingDependency(Authority<AwaitAssetDependencies> auth, std::coroutine_handle<> handle, std::span<Asset* const> dependencies, Asset* dependent) noexcept;
        LITL_API void onFrameStart() noexcept;

        [[nodiscard]] LITL_API AssetHandle getAsset(std::string_view resource) noexcept;

        /// <summary>
        /// Lists the names of all assets of a type that were found in the asset folders, in alphabetical order. They do not have to be loaded.
        /// Does not include what only exists inside of another asset, such as the materials of a model.
        /// </summary>
        [[nodiscard]] LITL_API std::vector<std::string> getAssetNames(AssetType type) noexcept;

        [[nodiscard]] LITL_API MaterialAssetHandle getMaterialHandle(std::string_view resource) noexcept;
        [[nodiscard]] LITL_API AssetStatus getMaterialAssetStatus(MaterialAssetHandle handle) noexcept;
        [[nodiscard]] LITL_API MaterialAsset* getMaterial(std::string_view resource) noexcept;
        [[nodiscard]] LITL_API MaterialAsset* getMaterial(MaterialAssetHandle handle) noexcept;
        [[nodiscard]] MaterialAssetHandle createMaterialAssetFromMemory(Authority<ModelAsset> auth, std::string_view key, import::MaterialIntermediateData intermediateData) noexcept;

        [[nodiscard]] LITL_API MeshAssetHandle getMeshHandle(std::string_view resource) noexcept;
        [[nodiscard]] LITL_API AssetStatus getMeshAssetStatus(MeshAssetHandle handle) noexcept;
        [[nodiscard]] LITL_API MeshAsset* getMesh(std::string_view resource) noexcept;
        [[nodiscard]] LITL_API MeshAsset* getMesh(MeshAssetHandle handle) noexcept;
        [[nodiscard]] LITL_API MeshRef getMeshRef(std::string_view resource) noexcept;
        [[nodiscard]] MeshAssetHandle createMeshAssetFromMemory(Authority<ModelAsset> auth, std::string_view key, GeoMesh geoMesh) noexcept;

        [[nodiscard]] LITL_API ModelAssetHandle getModelHandle(std::string_view resource) noexcept;
        [[nodiscard]] LITL_API AssetStatus getModelAssetStatus(ModelAssetHandle handle) noexcept;
        [[nodiscard]] LITL_API ModelAsset* getModel(std::string_view resource) noexcept;
        [[nodiscard]] LITL_API ModelAsset* getModel(ModelAssetHandle handle) noexcept;

        [[nodiscard]] LITL_API ShaderAssetHandle getShaderHandle(std::string_view resource) noexcept;
        [[nodiscard]] LITL_API AssetStatus getShaderAssetStatus(ShaderAssetHandle handle) noexcept;
        [[nodiscard]] LITL_API ShaderAsset* getShader(std::string_view resource) noexcept;
        [[nodiscard]] LITL_API ShaderAsset* getShader(ShaderAssetHandle handle) noexcept;

        [[nodiscard]] LITL_API TextAssetHandle getTextHandle(std::string_view resource) noexcept;
        [[nodiscard]] LITL_API AssetStatus getTextAssetStatus(TextAssetHandle handle) noexcept;
        [[nodiscard]] LITL_API TextAsset* getText(std::string_view resource) noexcept;
        [[nodiscard]] LITL_API TextAsset* getText(TextAssetHandle handle) noexcept;

        [[nodiscard]] LITL_API TextureAssetHandle getTextureHandle(std::string_view resource) noexcept;
        [[nodiscard]] LITL_API AssetStatus getTextureAssetStatus(TextureAssetHandle handle) noexcept;
        [[nodiscard]] LITL_API TextureAsset* getTexture(std::string_view resource) noexcept;
        [[nodiscard]] LITL_API TextureAsset* getTexture(TextureAssetHandle handle) noexcept;
        [[nodiscard]] TextureAssetHandle createTextureAssetFromMemory(Authority<ModelAsset> auth, std::string_view key, std::shared_ptr<import::TextureIntermediateData> intermediateData, TextureChannel channels) noexcept;

    private:

        struct Impl;
        ImplPtr<Impl, 1408u> m_impl;
    };
}

#endif