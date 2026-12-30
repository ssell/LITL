#include <filesystem>

#include "litl-core/directory.hpp"
#include "litl-core/string.hpp"
#include "litl-core/logging/logging.hpp"
#include "litl-engine/assets/fileAssetSource.hpp"

namespace litl
{
    namespace
    {
        struct AssetTypeMapping
        {
            AssetMappingPriority priority{ AssetMappingPriority::Low };
            AssetType assetType{ AssetType::Unknown };
            AssetFormat format{ AssetFormat::Unknown };
            import::ImportSourceType sourceType{ import::ImportSourceType::Unknown };
        };

        static const StringIdMap<AssetTypeMapping> g_assetTypeMap = {
            // Material
            { ".litlmat"_sid, { AssetMappingPriority::High, AssetType::Material, AssetFormat::Internal, import::ImportSourceType::MaterialLitl } },
            { ".litlbmat"_sid, { AssetMappingPriority::Medium, AssetType::Material, AssetFormat::Internal, import::ImportSourceType::MaterialLitlBinary } },

            // Mesh
            { ".litlbmsh"_sid, { AssetMappingPriority::High, AssetType::Mesh, AssetFormat::Internal, import::ImportSourceType::MeshLitlBinary } },

            // Model
            { ".litlmdl"_sid, { AssetMappingPriority::High, AssetType::Model, AssetFormat::Internal, import::ImportSourceType::ModelLitl } },
            { ".glb"_sid, { AssetMappingPriority::Medium, AssetType::Model, AssetFormat::External, import::ImportSourceType::ModelGlb } },
            //{ ".gltf"_sid, { AssetMappingPriority::Low, AssetType::Model, AssetFormat::External, import::ImportSourceType::ModelGltf } },
            //{ ".fbx"_sid, { AssetMappingPriority::Low, AssetType::Model, AssetFormat::External, import::ImportSourceType::ModelFbx } },
            { ".obj"_sid, { AssetMappingPriority::Low, AssetType::Model, AssetFormat::External, import::ImportSourceType::ModelObj } },

            // Shader Module
            { ".litlbshd"_sid, { AssetMappingPriority::High, AssetType::Shader, AssetFormat::Internal, import::ImportSourceType::ShaderLitlBinary } },
            { ".spv"_sid, { AssetMappingPriority::Medium, AssetType::Shader, AssetFormat::External, import::ImportSourceType::ShaderSpirv } },
            { ".slang"_sid, { AssetMappingPriority::Low, AssetType::Shader, AssetFormat::External, import::ImportSourceType::ShaderSlang } },

            // Text
            { ".txt"_sid, { AssetMappingPriority::Medium, AssetType::Text, AssetFormat::External, import::ImportSourceType::TextPlain } },
            { ".json"_sid, { AssetMappingPriority::Medium, AssetType::Text, AssetFormat::External, import::ImportSourceType::TextJson } },

            // Texture
            { ".litlbtex"_sid, { AssetMappingPriority::High, AssetType::Texture, AssetFormat::Internal, import::ImportSourceType::TextureLitlBinary } },
            { ".bmp"_sid, { AssetMappingPriority::Medium, AssetType::Texture, AssetFormat::External, import::ImportSourceType::TextureBmp } },
            //{ ".hdr"_sid, { AssetMappingPriority::Medium, AssetType::Texture, AssetFormat::External, import::ImportSourceType::TextureHdr } },
            { ".jpg"_sid, { AssetMappingPriority::Medium, AssetType::Texture, AssetFormat::External, import::ImportSourceType::TextureJpeg } },
            { ".jpeg"_sid, { AssetMappingPriority::Medium, AssetType::Texture, AssetFormat::External, import::ImportSourceType::TextureJpeg } },
            { ".png"_sid, { AssetMappingPriority::Medium, AssetType::Texture, AssetFormat::External, import::ImportSourceType::TexturePng } },
            { ".tga"_sid, { AssetMappingPriority::Medium, AssetType::Texture, AssetFormat::External, import::ImportSourceType::TextureTga } },
        };

        [[nodiscard]] std::string relativePathFromRoot(std::filesystem::path const& path, std::string_view root) noexcept
        {
            return path.lexically_relative(root).generic_string();;
        }

        [[nodiscard]] std::string assetKeyFromRoot(std::filesystem::path const& path, std::string_view root) noexcept
        {
            return toLowercase(path.lexically_relative(root).replace_extension().generic_string());
        }
    }

    FileAssetSource::FileAssetSource(std::string_view rootPath, std::string_view reservedFolder) noexcept
    {
        m_root = std::string(rootPath);

        if (!reservedFolder.empty())
        {
            m_reservedKeyPrefix = toLowercase(reservedFolder) + "/";
        }
    }

    void FileAssetSource::enumerate(std::vector<AssetRegistration>& registrations) noexcept
    {
        // Note that enumerate does not need to lock m_files as this is done on the main thread prior to calls to read, resolve, etc.

        if (!Directory::exists(m_root))
        {
            logError("Root directory '", m_root, "' provided to FileAssetSource does not exists.");
            return;
        }

        const uint32_t maxFileCount = Directory::fileCount(m_root, true);

        if (maxFileCount == 0u)
        {
            return;
        }

        for (auto const& fileEntry : std::filesystem::recursive_directory_iterator(m_root))
        {
            if (fileEntry.is_regular_file())
            {
                auto path = fileEntry.path();
                auto file = File(fileEntry);
                auto absPath = file.absolutePath();
                auto assetFileType = g_assetTypeMap.find(StringId(toLowercase(file.extension())));

                if (assetFileType != g_assetTypeMap.end())
                {
                    const auto relativePath = relativePathFromRoot(path, m_root);
                    const auto assetKey = assetKeyFromRoot(path, m_root);

                    if (!m_reservedKeyPrefix.empty() && assetKey.starts_with(m_reservedKeyPrefix))
                    {
                        logError("Skipping asset '", relativePath, "' in '", m_root, "', as '", m_reservedKeyPrefix, "' is reserved for the engine. Move it to another folder.");
                        continue;
                    }

                    const auto locator = AssetLocator{ .entryIndex = static_cast<uint32_t>(m_files.size()) };                   // .sourceIndex is populated by the AssetManager

                    m_files.push_back(file);

                    registrations.push_back(AssetRegistration{
                        .key = assetKey,
                        .location = describe(locator),
                        .hashedKey = StringId(assetKey),
                        .assetType = assetFileType->second.assetType,
                        .format = assetFileType->second.format,
                        .sourceType = assetFileType->second.sourceType,
                        .priority = static_cast<uint32_t>(assetFileType->second.priority),
                        .locator = locator
                    });
                }
            }
        }
    }

    bool FileAssetSource::read(AssetLocator locator, std::vector<std::byte>& bytes) noexcept
    {
        File const* file = getFileSafe(locator.entryIndex);
        
        if ((file == nullptr) || !file->readAllBytes(bytes))
        {
            return false;
        }

        return true;
    }

    std::string FileAssetSource::describe(AssetLocator locator) const noexcept
    {
        File const* file = getFileSafe(locator.entryIndex);

        if (file == nullptr)
        {
            return "FileAssetSource::UnknownPath";
        }

        return relativePathFromRoot(file->getFileSystemPath(), m_root);
    }

    bool FileAssetSource::resolve(AssetLocator base, std::string_view reference, AssetLocator& outLocator) noexcept
    {
        File const* file = getFileSafe(base.entryIndex);

        if (file == nullptr)
        {
            return false;
        }

        // Base file. Build the reference file location from this path.
        auto referencePath = File::ResolvePath(file->parentFolderPath(), reference);

        if (!referencePath.has_value())
        {
            return false;
        }

        outLocator.sourceIndex = base.sourceIndex;
        const File referenceFile{ referencePath.value() };

        {
            std::scoped_lock lock{ m_filesMutex };

            // First check if this a registered path already (unlikely)
            for (uint32_t entryIndex = 0u; entryIndex < m_files.size(); ++entryIndex)
            {
                if (m_files[entryIndex] == referenceFile)
                {
                    outLocator.entryIndex = entryIndex;
                    return true;
                }
            }

            // Otherwise we have to add 
            outLocator.entryIndex = static_cast<uint32_t>(m_files.size());
            m_files.push_back(referenceFile);

            return true;
        }
    }

    File const* FileAssetSource::getFileSafe(uint32_t index) const noexcept
    {
        std::scoped_lock lock{ m_filesMutex };

        if (index >= m_files.size())
        {
            return nullptr;
        }

        return &m_files[index];
    }
}