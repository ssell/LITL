#include <algorithm>
#include <memory>
#include <mutex>
#include <ranges>
#include <unordered_map>

#include "litl-core/assert.hpp"
#include "litl-core/string.hpp"
#include "litl-core/stringId.hpp"
#include "litl-core/handles/lockedHandlePool.hpp"
#include "litl-core/logging/logging.hpp"
#include "litl-core/math/geometry/geoMesh.hpp"
#include "litl-core/services/serviceProvider.hpp"
#include "litl-engine/assets/assetDependencies.hpp"
#include "litl-engine/assets/assetLoadTask.hpp"
#include "litl-engine/assets/assetManager.hpp"
#include "litl-engine/assets/fileAssetSource.hpp"
#include "litl-engine/objects/objectPool.hpp"
#include "litl-engine/tasks/taskManager.hpp"
#include "litl-engine/config.hpp"
#include "litl-engine/engine.hpp"
#include "litl-import/material/intermediate/materialIntermediateData.hpp"
#include "litl-import/texture/intermediate/textureIntermediateData.hpp"

namespace litl
{
    namespace
    {
        /// <summary>
        /// The folder, and so also the start of the asset keys, of everything that comes with the engine.
        /// </summary>
        static constexpr std::string_view g_engineAssetsName{ "litl" };
    }

    struct AssetManager::Impl
    {
    public:

        std::shared_ptr<ObjectPool> objectPool;
        std::shared_ptr<TaskManager> taskManager;
        StringIdMap<AssetRegistration> assetRegistrations;
        std::vector<std::unique_ptr<AssetSource>> assetSources;
        std::string shaderModuleFolder;                     // Import settings of the registrations point to this.

        std::mutex assetRegistrationsMutex{};
        std::mutex assetLoadMutex{};
        std::mutex pendingDependencyMutex{};

        LockedHandlePool<MaterialAsset, MaterialAssetHandleTag> materialAssetPool;
        LockedHandlePool<MeshAsset, MeshAssetHandleTag> meshAssetPool;
        LockedHandlePool<ModelAsset, ModelAssetHandleTag> modelAssetPool;
        LockedHandlePool<TextAsset, TextAssetHandleTag> textAssetPool;
        LockedHandlePool<ShaderAsset, ShaderAssetHandleTag> shaderAssetPool;
        LockedHandlePool<TextureAsset, TextureAssetHandleTag> textureAssetPool;

        std::vector<PendingAssetDependency> pendingDependencies;
        std::vector<PendingAssetDependency> pendingAtFrameStart;

        [[nodiscard]] std::string createAssetKey(std::string_view key) const noexcept
        {
            return toLowercase(key);
        }

        [[nodiscard]] StringId createHashedAssetKey(std::string_view key) const noexcept
        {
            return StringId(toLowercase(key));
        }

        std::string describe(AssetRegistration registration) const noexcept
        {
            if (registration.locator.sourceIndex < assetSources.size())
            {
                return assetSources[registration.locator.sourceIndex]->describe(registration.locator);
            }
            else
            {
                return "INVALID LOCATOR";
            }
        }

        AssetSource* getAssetSource(AssetLocator locator) noexcept
        {
            if (locator.sourceIndex < assetSources.size())
            {
                return assetSources[locator.sourceIndex].get();
            }
            else
            {
                return nullptr;
            }
        }

        /// <summary>
        /// Invoked during AssetManager setup. It searches the engine and project asset folders for all
        /// valid assets (based on extension) and creates placeholder unloaded asset handles for them.
        /// </summary>
        void populateAssetMap(AssetConfiguration const& config) noexcept
        {
            std::vector<AssetRegistration> allRegistrations; allRegistrations.reserve(512u);

            // Slang expects UTF-8.
            const auto shaderModuleFolderUtf8 = (config.engineFolder / g_engineAssetsName / "shaders").generic_u8string();
            shaderModuleFolder.assign(shaderModuleFolderUtf8.begin(), shaderModuleFolderUtf8.end());

            assetSources.reserve(2);    // update as list grows
            assetSources.push_back(std::make_unique<FileAssetSource>(config.engineFolder.string()));

            if (!config.projectFolder.empty())
            {
                assetSources.push_back(std::make_unique<FileAssetSource>(config.projectFolder.string(), g_engineAssetsName));
            }

            // ... assetSources.push_back(BundleAssetSource(...));
            // ... etc.

            // Fetch all assets across all sources.
            for (uint32_t assetSourceIndex = 0u; assetSourceIndex < static_cast<uint32_t>(assetSources.size()); ++assetSourceIndex)
            {
                const uint32_t startingIndex = static_cast<uint32_t>(allRegistrations.size());
                assetSources[assetSourceIndex]->enumerate(allRegistrations);

                for (uint32_t i = startingIndex; i < static_cast<uint32_t>(allRegistrations.size()); ++i)
                {
                    allRegistrations[i].locator.sourceIndex = assetSourceIndex;
                    allRegistrations[i].importSettings.shader.moduleFolder = shaderModuleFolder;
                    // ... todo adjust priority based on asset source type ...
                }
            }

            // Keep only the highest priority asset for each key
            for (uint32_t assetIndex = 0u; assetIndex < static_cast<uint32_t>(allRegistrations.size()); ++assetIndex)
            {
                const auto& assetRegistration = allRegistrations[assetIndex];
                const auto find = assetRegistrations.find(assetRegistration.hashedKey);

                if (find == assetRegistrations.end())
                {
                    assetRegistrations[assetRegistration.hashedKey] = std::move(allRegistrations[assetIndex]);
                }
                else
                {
                    if (allRegistrations[assetIndex].priority > find->second.priority)
                    {
                        logWarning("Conflicting asset key for '", assetRegistration.key, "' with location '", describe(assetRegistration), "' has higher priority than preexisting mapped asset and is replacing it.");
                        assetRegistrations[assetRegistration.hashedKey] = std::move(allRegistrations[assetIndex]);
                    }
                    else
                    {
                        logWarning("Conflicted asset key for '", assetRegistration.key, "' with path '", describe(assetRegistration), "' skipped due to equal or lower priority than preexisting mapped asset.");
                    }
                }
            }

            // Create placeholder base assets for each asset.
            for (auto& assetRegistration : assetRegistrations)
            {
                switch (assetRegistration.second.assetType)
                {
                case AssetType::Material:
                    createBaseMaterialAsset(assetRegistration.second, AssetStatus::Unloaded);
                    break;

                case AssetType::Mesh:
                    createBaseMeshAsset(assetRegistration.second, AssetStatus::Unloaded);
                    break;

                case AssetType::Model:
                    createBaseModelAsset(assetRegistration.second, AssetStatus::Unloaded);
                    break;

                case AssetType::Shader:
                    createBaseShaderAsset(assetRegistration.second, AssetStatus::Unloaded);
                    break;

                case AssetType::Text:
                    createBaseTextAsset(assetRegistration.second, AssetStatus::Unloaded);
                    break;

                case AssetType::Texture:
                    createBaseTextureAsset(assetRegistration.second, AssetStatus::Unloaded);
                    break;

                case AssetType::Unknown:
                default:
                    logWarning("Unknown/unhandled asset type for '", assetRegistration.second.key, "' with path '", describe(assetRegistration.second), "'.");
                    break;
                }
            }
        }

        // ---------------------------------------------------------------------------------
        // --- Generic Asset Load
        // ---------------------------------------------------------------------------------

        template<typename T> requires std::is_base_of_v<Asset, T>
        T createBaseAsset(AssetType type, AssetRegistration const& assetRegistration, AssetStatus initialStatus) noexcept
        {
            T asset{};

            asset.locator = assetRegistration.locator;
            asset.key = assetRegistration.key;
            asset.hashedKey = assetRegistration.hashedKey;
            asset.type = assetRegistration.assetType;
            asset.status.store(initialStatus, std::memory_order::relaxed);

            return asset;
        }

        [[nodiscard]] bool fetchAssetObject(Asset* asset) noexcept
        {
            if (asset == nullptr)
            {
                return false;
            }

            if ((asset->assetOps != nullptr) && (asset->assetOps->fetchAssetObject != nullptr))
            {
                if (!asset->assetOps->fetchAssetObject(asset, *objectPool))
                {
                    asset->setError(AssetErrorCode::InvalidObject);
                    return false;
                }
            }

            return true;
        }

        void initiateAssetLoadFromDisk(Asset* asset, AssetManager& assetManager) noexcept
        {
            auto findAssetRegistration = assetRegistrations.find(asset->hashedKey);

            if (findAssetRegistration == assetRegistrations.end())
            {
                logError("Failed to fetch asset registration for asset '", asset->key, "'");
                return;
            }

            taskManager->schedule(AssetLoadTask::loadFromDiskAsync({}, asset, *taskManager->getThreadPool(), *objectPool, assetManager, findAssetRegistration->second, getAssetSource(asset->locator)), true);
        }

        void initiateAssetLoadFromMemory(Asset* asset, AssetManager& assetManager) noexcept
        {
            auto findAssetRegistration = assetRegistrations.find(asset->hashedKey);

            if (findAssetRegistration == assetRegistrations.end())
            {
                logError("Failed to fetch asset registration for asset '", asset->key, "'");
                return;
            }

            taskManager->schedule(AssetLoadTask::loadFromMemoryAsync({}, asset, *taskManager->getThreadPool(), *objectPool, assetManager, findAssetRegistration->second), true);
        }

        // ---------------------------------------------------------------------------------
        // --- Material Asset
        // ---------------------------------------------------------------------------------

        /// <summary>
        /// Invoked during asset map population.
        /// This creates an unloaded material asset reference in the asset map that can be loaded via initiateMaterialAssetLoad.
        /// </summary>
        MaterialAssetHandle createBaseMaterialAsset(AssetRegistration& assetRegistration, AssetStatus initialStatus) noexcept
        {
            MaterialAsset asset = createBaseAsset<MaterialAsset>(AssetType::Material, assetRegistration, initialStatus);
            asset.materialHandle = MaterialHandle{};
            asset.assetOps = &MaterialAssetOps;

            const auto materialAssetHandle = materialAssetPool.create(asset);
            MaterialAsset* pooledAsset = materialAssetPool.get(materialAssetHandle);
            pooledAsset->selfHandle = AssetHandle::fromMaterialAssetHandle(materialAssetHandle);
            assetRegistration.handle = pooledAsset->selfHandle;

            return materialAssetHandle;
        }

        /// <summary>
        /// Invoked at runtime when the material is first requested (or requested after it has been unloaded).
        /// Enqueues a Task to load the material in from disk.
        /// </summary>
        void initiateMaterialAssetLoadFromDisk(MaterialAsset* asset, AssetManager& assetManager) noexcept
        {
            if (asset == nullptr)
            {
                return;
            }

            std::scoped_lock lock{ assetLoadMutex }; 

            AssetStatus expected = AssetStatus::Unloaded;

            if (!asset->status.compare_exchange_strong(expected, AssetStatus::Loading))
            {
                logInfo("Attempting to load Material asset from disk that is already loaded or loading. Asset key = '", asset->key, "'");
            }

            if (!asset->materialHandle.isValid())
            {
                // Ensure there is a valid handle to return to the caller, even if the material itself is not yet ready
                asset->materialHandle = objectPool->reserveMaterial({}, ObjectDescriptor{ .name = asset->key, .lifetime = ObjectLifetime::Application });

                if (!fetchAssetObject(asset))
                {
                    logError("Failed to fetch Material Asset underlying object for '", asset->key, "'");
                }
            }

            initiateAssetLoadFromDisk(asset, assetManager);
        }

        /// <summary>
        /// Invoked at runtime to enqueue a task when the material asset is being created from an intermediate material object already in memory.
        /// </summary>
        void initiateMaterialAssetLoadFromMemory(MaterialAsset* asset, AssetManager& assetManager) noexcept
        {
            if (asset == nullptr)
            {
                return;
            }

            std::scoped_lock lock{ assetLoadMutex };

            const auto currentStatus = asset->status.load(std::memory_order::relaxed);

            if (currentStatus == AssetStatus::Unloaded)
            {
                // Generally it should already be in the "Loading" state, but just in case...
                asset->status.store(AssetStatus::Loading, std::memory_order::relaxed);
            }
            else if (currentStatus != AssetStatus::Loading)
            {
                logWarning("Attempting to load Material asset from memory that is already loaded. Asset key = '", asset->key, "'");
                return;
            }

            initiateAssetLoadFromMemory(asset, assetManager);
        }

        // ---------------------------------------------------------------------------------
        // --- Mesh Asset
        // ---------------------------------------------------------------------------------

        /// <summary>
        /// Invoked during asset map population.
        /// This creates an unloaded mesh asset reference in the asset map that can be loaded via initiateMeshAssetLoad.
        /// </summary>
        MeshAssetHandle createBaseMeshAsset(AssetRegistration& assetRegistration, AssetStatus initialStatus) noexcept
        {
            MeshAsset asset = createBaseAsset<MeshAsset>(AssetType::Mesh, assetRegistration, initialStatus);
            asset.handle = MeshHandle{};
            asset.assetOps = &MeshAssetOps;

            const auto meshAssetHandle = meshAssetPool.create(asset);
            MeshAsset* pooledAsset = meshAssetPool.get(meshAssetHandle);
            pooledAsset->selfHandle = AssetHandle::fromMeshAssetHandle(meshAssetHandle);
            assetRegistration.handle = pooledAsset->selfHandle;

            return meshAssetHandle;
        }

        /// <summary>
        /// Invoked at runtime when the mesh is first requested (or requested after it has been unloaded).
        /// Enqueues a Task to load the mesh in from disk.
        /// </summary>
        void initiateMeshAssetLoadFromDisk(MeshAsset* asset, AssetManager& assetManager) noexcept
        {
            if (asset == nullptr)
            {
                return;
            }

            std::scoped_lock lock{ assetLoadMutex };

            AssetStatus expected = AssetStatus::Unloaded;

            if (!asset->status.compare_exchange_strong(expected, AssetStatus::Loading))
            {
                logInfo("Attempting to load Mesh asset from disk that is already loaded or loading. Asset key = '", asset->key, "'");
            }

            if (!asset->handle.isValid())
            {
                // Ensure there is a valid handle to return to the caller, even if the mesh itself is not yet ready
                asset->handle = objectPool->reserveMesh({}, ObjectDescriptor{ .name = asset->key, .lifetime = ObjectLifetime::Application });

                if (!fetchAssetObject(asset))
                {
                    logError("Failed to fetch Mesh Asset underlying object for '", asset->key, "'");
                }
            }

            initiateAssetLoadFromDisk(asset, assetManager);
        }

        /// <summary>
        /// Invoked at runtime to enqueue a task when the mesh asset is being created from an intermediate mesh object already in memory.
        /// </summary>
        void initiateMeshAssetLoadFromMemory(MeshAsset* asset, AssetManager& assetManager) noexcept
        {
            if (asset == nullptr)
            {
                return;
            }

            std::scoped_lock lock{ assetLoadMutex };

            const auto currentStatus = asset->status.load(std::memory_order::relaxed);

            if (currentStatus == AssetStatus::Unloaded)
            {
                // Generally it should already be in the "Loading" state, but just in case...
                asset->status.store(AssetStatus::Loading, std::memory_order::relaxed);
            }
            else if (currentStatus != AssetStatus::Loading)
            {
                logWarning("Attempting to load Mesh asset from memory that is already loaded. Asset key = '", asset->key, "'");
                return;
            }

            initiateAssetLoadFromMemory(asset, assetManager);
        }

        // ---------------------------------------------------------------------------------
        // --- Model Asset
        // ---------------------------------------------------------------------------------

        ModelAssetHandle createBaseModelAsset(AssetRegistration& assetRegistration, AssetStatus initialStatus) noexcept
        {
            ModelAsset asset = createBaseAsset<ModelAsset>(AssetType::Model, assetRegistration, initialStatus);
            asset.assetOps = &ModelAssetOps;

            const auto modelAssetHandle = modelAssetPool.create(asset);
            auto* pooledAsset = modelAssetPool.get(modelAssetHandle);
            pooledAsset->selfHandle = AssetHandle::fromModelAssetHandle(modelAssetHandle);
            assetRegistration.handle = pooledAsset->selfHandle;

            return modelAssetHandle;
        }

        void initiateModelAssetLoadFromDisk(ModelAsset* asset, AssetManager& assetManager) noexcept
        {
            if (asset == nullptr)
            {
                return;
            }

            std::scoped_lock lock{ assetLoadMutex };

            AssetStatus expected = AssetStatus::Unloaded;

            if (!asset->status.compare_exchange_strong(expected, AssetStatus::Loading))
            {
                logInfo("Attempting to load Model asset from disk that is already loaded or loading. Asset key = '", asset->key, "'");
            }

            initiateAssetLoadFromDisk(asset, assetManager);
        }

        // ---------------------------------------------------------------------------------
        // --- Shader Asset
        // ---------------------------------------------------------------------------------

        /// <summary>
        /// Invoked during asset map population.
        /// This creates an unloaded shader asset reference in the asset map that can be loaded via initiateShaderAssetLoad.
        /// </summary>
        ShaderAssetHandle createBaseShaderAsset(AssetRegistration& assetRegistration, AssetStatus initialStatus) noexcept
        {
            ShaderAsset asset = createBaseAsset<ShaderAsset>(AssetType::Shader, assetRegistration, initialStatus);
            asset.handle = ShaderHandle{};
            asset.assetOps = &ShaderAssetOps;

            const auto shaderAssetHandle = shaderAssetPool.create(asset);
            auto* pooledAsset = shaderAssetPool.get(shaderAssetHandle);
            pooledAsset->selfHandle = AssetHandle::fromShaderAssetHandle(shaderAssetHandle);
            assetRegistration.handle = pooledAsset->selfHandle;

            return shaderAssetHandle;
        }

        /// <summary>
        /// Invoked at runtime when the shader is first requested (or requested after it has been unloaded).
        /// Enqueues a Task to load the shader in from disk.
        /// </summary>
        void initiateShaderAssetLoadFromDisk(ShaderAsset* asset, AssetManager& assetManager) noexcept
        {
            if (asset == nullptr)
            {
                return;
            }

            std::scoped_lock lock{ assetLoadMutex };

            AssetStatus expected = AssetStatus::Unloaded;

            if (!asset->status.compare_exchange_strong(expected, AssetStatus::Loading))
            {
                logInfo("Attempting to load Shader asset from disk that is already loaded or loading. Asset key = '", asset->key, "'");
            }

            if (!asset->handle.isValid())
            {
                // Ensure there is a valid handle to return to the caller, even if the shader module itself is not yet ready
                asset->handle = objectPool->reserveShader({}, ObjectDescriptor{ .name = asset->key, .lifetime = ObjectLifetime::Application });

                if (!fetchAssetObject(asset))
                {
                    logError("Failed to fetch Shader Asset underlying object for '", asset->key, "'");
                }
            }

            initiateAssetLoadFromDisk(asset, assetManager);
        }

        // ---------------------------------------------------------------------------------
        // --- Text Asset
        // ---------------------------------------------------------------------------------

        /// <summary>
        /// Invoked during asset map population.
        /// This creates an unloaded text asset reference in the asset map that can be loaded via initiateTextAssetLoad.
        /// </summary>
        TextAssetHandle createBaseTextAsset(AssetRegistration& assetRegistration, AssetStatus initialStatus) noexcept
        {
            TextAsset asset = createBaseAsset<TextAsset>(AssetType::Text, assetRegistration, initialStatus);
            asset.handle = TextHandle{};
            asset.assetOps = &TextAssetOps;

            const auto textAssetHandle = textAssetPool.create(asset);
            auto* pooledAsset = textAssetPool.get(textAssetHandle);
            pooledAsset->selfHandle = AssetHandle::fromTextAssetHandle(textAssetHandle);
            assetRegistration.handle = pooledAsset->selfHandle;

            return textAssetHandle;
        }

        /// <summary>
        /// Invoked at runtime when the text is first requested (or requested after it has been unloaded).
        /// Enqueues a Task to load the text in from disk.
        /// </summary>
        void initiateTextAssetLoadFromDisk(TextAsset* asset, AssetManager& assetManager) noexcept
        {
            if (asset == nullptr)
            {
                return;
            }

            std::scoped_lock lock{ assetLoadMutex };

            AssetStatus expected = AssetStatus::Unloaded;

            if (!asset->status.compare_exchange_strong(expected, AssetStatus::Loading))
            {
                logInfo("Attempting to load Text asset from disk that is already loaded or loading. Asset key = '", asset->key, "'");
            }

            if (!asset->handle.isValid())
            {
                // Ensure there is a valid handle to return to the caller, even if the text itself is not yet ready
                asset->handle = objectPool->reserveText({});

                if (!fetchAssetObject(asset))
                {
                    logError("Failed to fetch Text Asset underlying object for '", asset->key, "'");
                }
            }

            initiateAssetLoadFromDisk(asset, assetManager);
        }

        // ---------------------------------------------------------------------------------
        // --- Texture Asset
        // ---------------------------------------------------------------------------------

        /// <summary>
        /// Invoked during asset map population.
        /// This creates an unloaded texture asset reference in the asset map that can be loaded via initiateTextureAssetLoad.
        /// </summary>
        TextureAssetHandle createBaseTextureAsset(AssetRegistration& assetRegistration, AssetStatus initialStatus) noexcept
        {
            TextureAsset asset = createBaseAsset<TextureAsset>(AssetType::Texture, assetRegistration, initialStatus);
            asset.handle = TextureHandle{};
            asset.assetOps = &TextureAssetOps;

            const auto textureAssetHandle = textureAssetPool.create(asset);
            auto* pooledAsset = textureAssetPool.get(textureAssetHandle);
            pooledAsset->selfHandle = AssetHandle::fromTextureAssetHandle(textureAssetHandle);
            assetRegistration.handle = pooledAsset->selfHandle;

            return textureAssetHandle;
        }

        /// <summary>
        /// Invoked at runtime when the texture is first requested (or requested after it has been unloaded).
        /// Enqueues a Task to load the texture in from disk.
        /// </summary>
        void initiateTextureAssetLoadFromDisk(TextureAsset* asset, AssetManager& assetManager) noexcept
        {
            if (asset == nullptr)
            {
                return;
            }

            std::scoped_lock lock{ assetLoadMutex };

            AssetStatus expected = AssetStatus::Unloaded;

            if (!asset->status.compare_exchange_strong(expected, AssetStatus::Loading))
            {
                logInfo("Attempting to load Texture asset from disk that is already loaded or loading. Asset key = '", asset->key, "'");
            }

            if (!asset->handle.isValid())
            {
                // Ensure there is a valid handle to return to the caller, even if the texture itself is not yet ready
                asset->handle = objectPool->reserveTexture({}, ObjectDescriptor{ .name = asset->key, .lifetime = ObjectLifetime::Application });

                if (!fetchAssetObject(asset))
                {
                    logError("Failed to fetch Texture Asset underlying object for '", asset->key, "'");
                }
            }

            initiateAssetLoadFromDisk(asset, assetManager);
        }

        /// <summary>
        /// Invoked at runtime to enqueue a task when the texture asset is being created from an intermediate texture object already in memory.
        /// </summary>
        void initiateTextureAssetLoadFromMemory(TextureAsset* asset, AssetManager& assetManager) noexcept
        {
            if (asset == nullptr)
            {
                return;
            }

            std::scoped_lock lock{ assetLoadMutex };

            const auto currentStatus = asset->status.load(std::memory_order::relaxed);

            if (currentStatus == AssetStatus::Unloaded)
            {
                asset->status.store(AssetStatus::Loading, std::memory_order::relaxed);
            }
            else if (currentStatus != AssetStatus::Loading)
            {
                logWarning("Attempting to load Texture asset from memory that is already loaded. Asset key = '", asset->key, "'");
                return;
            }

            initiateAssetLoadFromMemory(asset, assetManager);
        }
    };

    AssetManager::AssetManager()
    {

    }

    AssetManager::~AssetManager()
    {
        // ... needed as this is an injected service and will reside in a shared_ptr ...
    }

    void AssetManager::setup(Authority<Engine> auth, ServiceProvider& services) noexcept
    {
        m_impl->objectPool = services.get<ObjectPool>();
        m_impl->taskManager = services.get<TaskManager>();

        LITL_FATAL_ASSERT_MSG((m_impl->objectPool != nullptr), "Failed to inject ObjectPool into AssetManager");
        LITL_FATAL_ASSERT_MSG((m_impl->taskManager != nullptr), "Failed to inject TaskManager into AssetManager");

        const auto config = services.get<Configuration>();
        LITL_FATAL_ASSERT_MSG((config != nullptr), "Failed to inject Configuration into AssetManager");

        m_impl->populateAssetMap(config->assets);
    }

    void AssetManager::destroy(Authority<Engine> auth) noexcept
    {
        logInfo("Destroying AssetManager ...");
    }

    void AssetManager::registerAwaitingDependency(Authority<AwaitAssetDependencies> auth, std::coroutine_handle<> handle, std::span<Asset* const> dependencies, Asset* dependent) noexcept
    {
        LITL_FATAL_ASSERT_MSG(dependent != nullptr, "Null dependency passed to AssetManager::registerAwaitingDependency");

        std::vector<Asset*> dependencyVector(dependencies.begin(), dependencies.end());

        {
            std::scoped_lock lock{ m_impl->pendingDependencyMutex };
            m_impl->pendingDependencies.emplace_back(handle, std::move(dependencyVector), dependent, 0u);
        }
    }

    void AssetManager::onFrameStart() noexcept
    {
        m_impl->pendingAtFrameStart.clear();

        {
            std::scoped_lock lock{ m_impl->pendingDependencyMutex };

            if (m_impl->pendingDependencies.empty())
            {
                return;
            }

            m_impl->pendingAtFrameStart.swap(m_impl->pendingDependencies);
        }

        for (auto& pending : m_impl->pendingAtFrameStart)
        {
            const bool donePending = std::ranges::all_of(pending.dependencies, [](Asset const* dependency) noexcept -> bool
                {
                    const auto status = dependency->status.load(std::memory_order::relaxed);
                    return (status == AssetStatus::InMemory) || (status == AssetStatus::Error);
                });

            if (donePending)
            {
                TaskThreadQueue::GetMainThreadQueue().schedule(pending.handle);
                pending.framesPending = 0u;
                continue;
            }

            pending.framesPending++;

            // ... todo determine how frames indicate a dependency has stalled and is failing to load ...
        }

        {
            std::scoped_lock lock{ m_impl->pendingDependencyMutex };

            for (auto& pending : m_impl->pendingAtFrameStart)
            {
                if (pending.framesPending != 0u)
                {
                    m_impl->pendingDependencies.push_back(std::move(pending));
                }
            }
        }
    }

    AssetHandle AssetManager::getAsset(std::string_view resource) noexcept
    {
        const auto key = m_impl->createHashedAssetKey(resource);

        {
            std::scoped_lock lock{ m_impl->assetRegistrationsMutex };

            auto find = m_impl->assetRegistrations.find(key);

            if (find != m_impl->assetRegistrations.end())
            {
                return find->second.handle;
            }

            return {};
        }
    }

    std::vector<std::string> AssetManager::getAssetNames(AssetType type) noexcept
    {
        std::vector<std::string> names{};

        {
            std::scoped_lock lock{ m_impl->assetRegistrationsMutex };

            for (auto const& [hashedKey, registration] : m_impl->assetRegistrations)
            {
                // Assets that were created from memory have no source.
                if ((registration.assetType == type) && (registration.locator.sourceIndex != constants::uint32_null_index))
                {
                    names.push_back(registration.key);
                }
            }
        }

        std::ranges::sort(names);
        return names;
    }

    // -------------------------------------------------------------------------------------
    // --- Get Material
    // -------------------------------------------------------------------------------------

    MaterialAssetHandle AssetManager::getMaterialHandle(std::string_view resource) noexcept
    {
        auto assetHandle = getAsset(resource);

        if (assetHandle.type == AssetType::Material)
        {
            return assetHandle.materialHandle;
        }

        return {};
    }

    AssetStatus AssetManager::getMaterialAssetStatus(MaterialAssetHandle handle) noexcept
    {
        auto* asset = m_impl->materialAssetPool.get(handle);

        if (asset == nullptr)
        {
            return AssetStatus::Invalid;
        }

        return asset->status.load(std::memory_order::relaxed);
    }

    MaterialAsset* AssetManager::getMaterial(std::string_view resource) noexcept
    {
        auto handle = getMaterialHandle(resource);
        return getMaterial(handle);
    }

    MaterialAsset* AssetManager::getMaterial(MaterialAssetHandle handle) noexcept
    {
        MaterialAsset* material = m_impl->materialAssetPool.get(handle);

        if (material == nullptr)
        {
            return nullptr;
        }

        if (material->status.load(std::memory_order::relaxed) == AssetStatus::Unloaded)
        {
            m_impl->initiateMaterialAssetLoadFromDisk(material, *this);
        }

        return material;
    }

    MaterialAssetHandle AssetManager::createMaterialAssetFromMemory(Authority<ModelAsset> auth, std::string_view key, import::MaterialIntermediateData intermediateData) noexcept
    {
        const std::string assetKey = m_impl->createAssetKey(key);
        const StringId hashedAssetKey = StringId(assetKey);

        MaterialAssetHandle materialAssetHandle{};

        {
            // When creating from memory, we may be racing against a reader as this is not done in a preprocess step like with disk-based assets.
            std::scoped_lock lock{ m_impl->assetRegistrationsMutex };

            auto find = m_impl->assetRegistrations.find(hashedAssetKey);

            // Does the key already exist? If so, return the handle if it is also a MaterialHandle.
            if (find != m_impl->assetRegistrations.end())
            {
                if (find->second.handle.type == AssetType::Material)
                {
                    return find->second.handle.materialHandle;
                }
                else
                {
                    logWarning("AssetManager::createMaterialAssetFromMemory failed as the key '", assetKey, "' already exists but is associated with a non-material asset type (", static_cast<uint32_t>(find->second.handle.type), ")");
                    return {};
                }
            }

            AssetRegistration assetRegistration {
                .key = assetKey,
                .location = "",
                .hashedKey = hashedAssetKey,
                .assetType = AssetType::Material,
                .format = AssetFormat::Internal,
                .sourceType = import::ImportSourceType::MaterialLitlBinary,
                .priority = 0u,
                .locator = {},          // Default/null locator as this asset is sourced from memory and not disk
                .handle = {}            // Will be made by createBaseMaterialAsset
            };

            // Key is not yet occupied. Create an unloaded material asset at it.
            materialAssetHandle = m_impl->createBaseMaterialAsset(assetRegistration, AssetStatus::Loading);

            // Track the new registration
            m_impl->assetRegistrations[hashedAssetKey] = assetRegistration;
        }

        auto* materialAsset = m_impl->materialAssetPool.get(materialAssetHandle);

        if (materialAsset == nullptr)
        {
            // Should not get here.
            logWarning("AssetManager::createMaterialAssetFromMemory failed to retrieve newly created unloaded Material asset '", assetKey, "'");
            return {};
        }

        materialAsset->materialHandle = m_impl->objectPool->reserveMaterial({}, ObjectDescriptor{ .name = assetKey, .lifetime = ObjectLifetime::Application });

        if (!MaterialAsset::fetchAssetObject(materialAsset, *m_impl->objectPool))
        {
            logWarning("AssetManager::createMaterialAssetFromMemory failed to fetch underlying object for Material asset '", assetKey, "'");
            materialAsset->setError(AssetErrorCode::InvalidObject);
            return materialAssetHandle;
        }

        // Unlike a mesh, a material is not complete once its intermediate data is in place: the shader (and texture)
        // dependencies still have to be resolved, which MaterialAsset::gatherAssetDependencies and processOnMain do.
        materialAsset->materialIntermediateData = std::make_shared<import::MaterialIntermediateData>(std::move(intermediateData));

        m_impl->initiateMaterialAssetLoadFromMemory(materialAsset, *this);

        return materialAssetHandle;
    }

    // -------------------------------------------------------------------------------------
    // --- Get Mesh
    // -------------------------------------------------------------------------------------

    MeshAssetHandle AssetManager::getMeshHandle(std::string_view resource) noexcept
    {
        auto assetHandle = getAsset(resource);

        if (assetHandle.type != AssetType::Mesh)
        {
            return {};
        }

        return assetHandle.meshHandle;
    }

    AssetStatus AssetManager::getMeshAssetStatus(MeshAssetHandle handle) noexcept
    {
        auto* asset = m_impl->meshAssetPool.get(handle);

        if (asset == nullptr)
        {
            return AssetStatus::Invalid;
        }

        return asset->status.load(std::memory_order::relaxed);
    }

    MeshAsset* AssetManager::getMesh(std::string_view resource) noexcept
    {
        auto handle = getMeshHandle(resource);
        return getMesh(handle);
    }

    MeshAsset* AssetManager::getMesh(MeshAssetHandle handle) noexcept
    {
        MeshAsset* mesh = m_impl->meshAssetPool.get(handle);

        if (mesh == nullptr)
        {
            return nullptr;
        }

        if (mesh->status.load(std::memory_order::relaxed) == AssetStatus::Unloaded)
        {
            m_impl->initiateMeshAssetLoadFromDisk(mesh, *this);
        }

        return mesh;
    }

    MeshRef AssetManager::getMeshRef(std::string_view resource) noexcept
    {
        MeshAsset* meshAsset = getMesh(resource);

        if ((meshAsset == nullptr) || (meshAsset->mesh == nullptr))
        {
            return {};
        }

        return MeshRef{ .handle = meshAsset->handle };
    }

    MeshAssetHandle AssetManager::createMeshAssetFromMemory(Authority<ModelAsset> auth, std::string_view key, GeoMesh geoMesh) noexcept
    {
        const std::string assetKey = m_impl->createAssetKey(key);
        const StringId hashedAssetKey = StringId(assetKey);

        MeshAssetHandle meshAssetHandle{};

        {
            // When creating from memory, we may be racing against a reader as this is not done in a preprocess step like with disk-based assets.
            std::scoped_lock lock{ m_impl->assetRegistrationsMutex };

            auto find = m_impl->assetRegistrations.find(hashedAssetKey);

            // Does the key already exist? If so, return the handle if it is also a MeshHandle.
            if (find != m_impl->assetRegistrations.end())
            {
                if (find->second.handle.type == AssetType::Mesh)
                {
                    return find->second.handle.meshHandle;
                }
                else
                {
                    logWarning("AssetManager::createMeshAssetFromMemory failed as the key '", assetKey, "' already exists but is associated with a non-mesh asset type (", static_cast<uint32_t>(find->second.handle.type), ")");
                    return {};
                }
            }

            AssetRegistration assetRegistration {
                .key = assetKey,
                .location = "",
                .hashedKey = hashedAssetKey,
                .assetType = AssetType::Mesh,
                .format = AssetFormat::Internal,
                .sourceType = import::ImportSourceType::MeshLitlBinary,
                .priority = 0u,
                .locator = {},          // Default/null locator as this asset is sourced from memory and not disk
                .handle = {}            // Will be made by createBaseMeshAsset
            };

            // Key is not yet occupied. Create an unloaded mesh asset at it.
            meshAssetHandle = m_impl->createBaseMeshAsset(assetRegistration, AssetStatus::Loading);

            // Track the new registration
            m_impl->assetRegistrations[hashedAssetKey] = assetRegistration;
        }

        auto* meshAsset = m_impl->meshAssetPool.get(meshAssetHandle);

        if (meshAsset == nullptr)
        {
            // Should not get here.
            logWarning("AssetManager::createMeshAssetFromMemory failed to retrieve newly created unloaded Mesh asset '", assetKey, "'");
            return {};
        }

        meshAsset->handle = m_impl->objectPool->reserveMesh({}, ObjectDescriptor{ .name = assetKey, .lifetime = ObjectLifetime::Application });
        
        if (!MeshAsset::fetchAssetObject(meshAsset, *m_impl->objectPool))
        {
            logWarning("AssetManager::createMeshAssetFromMemory failed to fetch underlying object for Mesh asset '", assetKey, "'");
            meshAsset->setError(AssetErrorCode::InvalidObject);
            return meshAssetHandle;
        }

        meshAsset->mesh->getGeoMesh() = std::move(geoMesh);

        m_impl->initiateMeshAssetLoadFromMemory(meshAsset, *this);

        return meshAssetHandle;
    }

    // -------------------------------------------------------------------------------------
    // --- Get Model
    // -------------------------------------------------------------------------------------

    ModelAssetHandle AssetManager::getModelHandle(std::string_view resource) noexcept
    {
        auto assetHandle = getAsset(resource);

        if (assetHandle.type != AssetType::Model)
        {
            return {};
        }

        return assetHandle.modelHandle;
    }

    AssetStatus AssetManager::getModelAssetStatus(ModelAssetHandle handle) noexcept
    {
        auto* asset = m_impl->modelAssetPool.get(handle);

        if (asset == nullptr)
        {
            return AssetStatus::Invalid;
        }

        return asset->status.load(std::memory_order::relaxed);
    }

    ModelAsset* AssetManager::getModel(std::string_view resource) noexcept
    {
        auto handle = getModelHandle(resource);
        return getModel(handle);
    }

    ModelAsset* AssetManager::getModel(ModelAssetHandle handle) noexcept
    {
        ModelAsset* model = m_impl->modelAssetPool.get(handle);

        if (model == nullptr)
        {
            return nullptr;
        }

        if (model->status.load(std::memory_order::relaxed) == AssetStatus::Unloaded)
        {
            m_impl->initiateModelAssetLoadFromDisk(model, *this);
        }

        return model;
    }

    // -------------------------------------------------------------------------------------
    // --- Get Shader Module
    // -------------------------------------------------------------------------------------

    ShaderAssetHandle AssetManager::getShaderHandle(std::string_view resource) noexcept
    {
        auto assetHandle = getAsset(resource);

        if (assetHandle.type != AssetType::Shader)
        {
            return {};
        }

        return assetHandle.shaderHandle;
    }

    AssetStatus AssetManager::getShaderAssetStatus(ShaderAssetHandle handle) noexcept
    {
        auto* asset = m_impl->shaderAssetPool.get(handle);

        if (asset == nullptr)
        {
            return AssetStatus::Invalid;
        }

        return asset->status.load(std::memory_order::relaxed);
    }

    ShaderAsset* AssetManager::getShader(std::string_view resource) noexcept
    {
        auto handle = getShaderHandle(resource);
        return getShader(handle);
    }

    ShaderAsset* AssetManager::getShader(ShaderAssetHandle handle) noexcept
    {
        ShaderAsset* shaderModule = m_impl->shaderAssetPool.get(handle);

        if (shaderModule == nullptr)
        {
            return nullptr;
        }

        if (shaderModule->status.load(std::memory_order::relaxed) == AssetStatus::Unloaded)
        {
            m_impl->initiateShaderAssetLoadFromDisk(shaderModule, *this);
        }

        return shaderModule;
    }

    // -------------------------------------------------------------------------------------
    // --- Get Text
    // -------------------------------------------------------------------------------------

    TextAssetHandle AssetManager::getTextHandle(std::string_view resource) noexcept
    {
        auto assetHandle = getAsset(resource);

        if (assetHandle.type != AssetType::Text)
        {
            return {};
        }

        return assetHandle.textHandle;
    }

    AssetStatus AssetManager::getTextAssetStatus(TextAssetHandle handle) noexcept
    {
        auto* asset = m_impl->textAssetPool.get(handle);

        if (asset == nullptr)
        {
            return AssetStatus::Invalid;
        }

        return asset->status.load(std::memory_order::relaxed);
    }

    TextAsset* AssetManager::getText(std::string_view resource) noexcept
    {
        auto handle = getTextHandle(resource);
        return getText(handle);
    }

    TextAsset* AssetManager::getText(TextAssetHandle handle) noexcept
    {
        TextAsset* text = m_impl->textAssetPool.get(handle);

        if (text == nullptr)
        {
            return nullptr;
        }

        if (text->status.load(std::memory_order::relaxed) == AssetStatus::Unloaded)
        {
            m_impl->initiateTextAssetLoadFromDisk(text, *this);
        }

        return text;
    }

    // -------------------------------------------------------------------------------------
    // --- Get Texture
    // -------------------------------------------------------------------------------------

    TextureAssetHandle AssetManager::getTextureHandle(std::string_view resource) noexcept
    {
        auto assetHandle = getAsset(resource);

        if (assetHandle.type != AssetType::Texture)
        {
            return {};
        }

        return assetHandle.textureHandle;
    }

    AssetStatus AssetManager::getTextureAssetStatus(TextureAssetHandle handle) noexcept
    {
        auto* asset = m_impl->textureAssetPool.get(handle);

        if (asset == nullptr)
        {
            return AssetStatus::Invalid;
        }

        return asset->status.load(std::memory_order::relaxed);
    }

    TextureAsset* AssetManager::getTexture(std::string_view resource) noexcept
    {
        auto handle = getTextureHandle(resource);
        return getTexture(handle);
    }

    TextureAsset* AssetManager::getTexture(TextureAssetHandle handle) noexcept
    {
        TextureAsset* texture = m_impl->textureAssetPool.get(handle);

        if (texture == nullptr)
        {
            return nullptr;
        }

        if (texture->status.load(std::memory_order::relaxed) == AssetStatus::Unloaded)
        {
            m_impl->initiateTextureAssetLoadFromDisk(texture, *this);
        }

        return texture;
    }

    TextureAssetHandle AssetManager::createTextureAssetFromMemory(Authority<ModelAsset> auth, std::string_view key, std::shared_ptr<import::TextureIntermediateData> intermediateData, TextureChannel channels) noexcept
    {
        if (intermediateData == nullptr)
        {
            return {};
        }

        const std::string assetKey = m_impl->createAssetKey(key);
        const StringId hashedAssetKey = StringId(assetKey);

        TextureAssetHandle textureAssetHandle{};

        {
            std::scoped_lock lock{ m_impl->assetRegistrationsMutex };

            auto find = m_impl->assetRegistrations.find(hashedAssetKey);

            if (find != m_impl->assetRegistrations.end())
            {
                if (find->second.handle.type == AssetType::Texture)
                {
                    return find->second.handle.textureHandle;
                }

                logWarning("AssetManager::createTextureAssetFromMemory failed as the key '", assetKey, "' already exists but is associated with a non-texture asset type (", static_cast<uint32_t>(find->second.handle.type), ")");
                return {};
            }

            AssetRegistration assetRegistration{
                .key = assetKey,
                .location = "",
                .hashedKey = hashedAssetKey,
                .assetType = AssetType::Texture,
                .format = AssetFormat::Internal,
                .sourceType = import::ImportSourceType::TextureLitlBinary,
                .priority = 0u,
                .locator = {},
                .handle = {}
            };

            // TextureAsset::processOnMain reads mipmaps (and residesInTextureTable) from the registration.
            assetRegistration.importSettings.texture.mipmaps = intermediateData->getDataDescriptor().mipmaps;
            assetRegistration.importSettings.texture.channel = channels;

            textureAssetHandle = m_impl->createBaseTextureAsset(assetRegistration, AssetStatus::Loading);
            m_impl->assetRegistrations[hashedAssetKey] = assetRegistration;
        }

        auto* textureAsset = m_impl->textureAssetPool.get(textureAssetHandle);

        if (textureAsset == nullptr)
        {
            logWarning("AssetManager::createTextureAssetFromMemory failed to retrieve newly created unloaded Texture asset '", assetKey, "'");
            return {};
        }

        textureAsset->handle = m_impl->objectPool->reserveTexture({}, ObjectDescriptor{ .name = assetKey, .lifetime = ObjectLifetime::Application });

        if (!TextureAsset::fetchAssetObject(textureAsset, *m_impl->objectPool))
        {
            logWarning("AssetManager::createTextureAssetFromMemory failed to fetch underlying object for Texture asset '", assetKey, "'");
            textureAsset->setError(AssetErrorCode::InvalidObject);
            return textureAssetHandle;
        }

        textureAsset->textureIntermediateData = std::move(intermediateData);
        m_impl->initiateTextureAssetLoadFromMemory(textureAsset, *this);

        return textureAssetHandle;
    }
}