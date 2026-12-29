#include <algorithm>
#include <atomic>
#include <format>
#include <iterator>
#include <memory>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "litl-core/directory.hpp"
#include "litl-core/file.hpp"
#include "litl-core/string.hpp"
#include "litl-core/stringId.hpp"
#include "litl-import/importService.hpp"

// Material
#include "litl-import/material/export/materialExporter.hpp"
#include "litl-import/material/import/litlmat.hpp"

// Mesh
#include "litl-import/mesh/export/meshExporter.hpp"
#include "litl-import/mesh/import/fbx.hpp"
#include "litl-import/mesh/import/gltf.hpp"

// Model
#include "litl-import/model/export/modelExporter.hpp"
#include "litl-import/model/import/glb.hpp"
#include "litl-import/model/import/obj.hpp"

// Shader
#include "litl-import/shader/export/shaderExporter.hpp"
#include "litl-import/shader/import/slang.hpp"
#include "litl-import/shader/import/spirv.hpp"

// Texture
#include "litl-import/texture/export/textureExporter.hpp"
#include "litl-import/texture/import/bmp.hpp"
#include "litl-import/texture/import/jpeg.hpp"
#include "litl-import/texture/import/png.hpp"
#include "litl-import/texture/import/tga.hpp"

namespace litl::import
{
    class ImportService::EmbeddedImportService : public EmbeddedImporter
    {
    public:

        EmbeddedImportService(ImporterRegistry& registry, ImportedData& data) : importerRegistry(registry), importedData(data) {}

        ImporterRegistry& importerRegistry;
        ImportedData& importedData;

        std::vector<std::optional<uint32_t>> importEmbedded(std::span<EmbeddedImportRequest const> requests) const noexcept override
        {
            // Each request is imported into its own ImportedData, so that the threads share nothing but the (read-only) registry.
            struct EmbeddedImport
            {
                ImportedData data;
                bool success{ false };
            };

            std::vector<EmbeddedImport> imports(requests.size());
            std::atomic<size_t> nextRequest{ 0ull };

            const auto processRequests = [&]() noexcept
            {
                for (size_t i = nextRequest.fetch_add(1ull); i < requests.size(); i = nextRequest.fetch_add(1ull))
                {
                    imports[i].success = importRequest(requests[i], imports[i].data);
                }
            };

            {
                // These are short-lived threads instead of TaskThreadPool tasks as we are most likely already running on one of the pool workers.
                // Waiting on the pool from within one of its own workers would deadlock once every worker is doing so.
                const size_t threadCount = std::min(requests.size(), getMaxImportThreads());
                std::vector<std::jthread> helperThreads;

                for (size_t i = 1ull; i < threadCount; ++i)
                {
                    helperThreads.emplace_back(processRequests);
                }

                processRequests();
            }

            std::vector<std::optional<uint32_t>> itemIndices(requests.size(), std::nullopt);

            for (size_t i = 0ull; i < imports.size(); ++i)
            {
                auto& items = imports[i].data.items;

                if (imports[i].success && !items.empty())
                {
                    itemIndices[i] = static_cast<uint32_t>(importedData.items.size());
                    importedData.items.insert(importedData.items.end(), std::make_move_iterator(items.begin()), std::make_move_iterator(items.end()));
                }
            }

            return itemIndices;
        }

    private:

        /// <summary>
        /// The most threads, including the calling one, that are used for a set of embedded imports.
        /// Half of the logical cores leaves room for the main thread and the other workers. Each thread also holds a full decoded image, so this is capped.
        /// </summary>
        [[nodiscard]] static size_t getMaxImportThreads() noexcept
        {
            return std::clamp(static_cast<size_t>(std::thread::hardware_concurrency()) / 2ull, size_t{ 1 }, size_t{ 8 });
        }

        /// <summary>
        /// Imports a single request. This is called from multiple threads at once.
        /// </summary>
        [[nodiscard]] bool importRequest(EmbeddedImportRequest const& request, ImportedData& requestData) const noexcept
        {
            // Only certain types are allowed for embedded importing. This is to avoid multi-nested imports.
            switch (request.sourceType)
            {
                // Explicitly allowed
            case ImportSourceType::TextureBmp:
            case ImportSourceType::TextureHdr:
            case ImportSourceType::TextureJpeg:
            case ImportSourceType::TexturePng:
            case ImportSourceType::TextureTga:
                break;

                // Everything else rejected
            default:
                logError("Requested to perform embedded import of restricted type '", static_cast<uint32_t>(request.sourceType), "' which does not allow embedded import.");
                return false;
            }

            auto importer = importerRegistry.create(request.sourceType);

            if (importer == nullptr)
            {
                logError("Failed to retrieve importer of type '", static_cast<uint32_t>(request.sourceType), "' for embedded import service.");
                return false;
            }

            const ImportContext context{
                .location = request.name,
                .settings = request.settings,
                .companions = {},
                .embeddedImporter = *this
            };

            const Result embeddedImportResult = importer->import(context, request.sourceBytes, requestData);

            if (!embeddedImportResult.success)
            {
                logError("Embedded import of type '", static_cast<uint32_t>(request.sourceType), "' failed with code ", static_cast<uint32_t>(embeddedImportResult.error), " and message '", embeddedImportResult.message, "'");
                return false;
            }

            return true;
        }
    };

    ImportService::ImportService()
    {
        registerProcessors();
    }

    ImportService::~ImportService()
    {
        // ... required as this is an injectable service and can live in a std::shared_ptr ...
    }

    void ImportService::registerProcessors() noexcept
    {
        // Material
        m_exporterRegistry.add<MaterialExporter>();
        m_importerRegistry.add<LitlMatImporter>();

        // Mesh
        m_exporterRegistry.add<MeshExporter>();
        m_importerRegistry.add<FbxImporter>();
        m_importerRegistry.add<GltfImporter>();

        // Model
        m_exporterRegistry.add<ModelExporter>();
        m_importerRegistry.add<GlbImporter>();
        m_importerRegistry.add<ObjImporter>();

        // Shader
        m_exporterRegistry.add<ShaderExporter>();
        m_importerRegistry.add<SlangImporter>();
        m_importerRegistry.add<SpirvImporter>();

        // Texture
        m_exporterRegistry.add<TextureExporter>();
        m_importerRegistry.add<BmpImporter>();
        m_importerRegistry.add<JpegImporter>();
        m_importerRegistry.add<PngImporter>();
        m_importerRegistry.add<TgaImporter>();
    }

    Result ImportService::scanForDependencies(ImportSourceType sourceType, std::string_view location, std::span<std::byte const> sourceBytes, ImportSettings const& settings, std::vector<ImportDependency>& outDependencies) noexcept
    {
        auto importer = m_importerRegistry.create(sourceType);

        if (importer == nullptr)
        {
            return Result::Error(ErrorType::NoImporterForSourceType);
        }

        return importer->scanDependencies(location, sourceBytes, settings, outDependencies);
    }

    Result ImportService::importForMemory(ImportSourceType sourceType, std::string_view location, std::span<std::byte const> sourceBytes, ImportSettings const& settings, std::span<ImportCompanion const> companions, ImportedData& importedData, bool shouldPrepare) noexcept
    {
        auto importer = m_importerRegistry.create(sourceType);

        if (importer == nullptr)
        {
            return Result::Error(ErrorType::NoImporterForSourceType);
        }

        EmbeddedImportService embeddedImporter(m_importerRegistry, importedData);

        const ImportContext context{
            .location = location,
            .settings = settings,
            .companions = companions,
            .embeddedImporter = embeddedImporter
        };

        Result const importResult = importer->import(context, sourceBytes, importedData);

        if (!importResult.success)
        {
            return importResult;
        }

        sanitizeAndDeduplicateImportedItemNames(importedData);
        
        for (uint32_t i = 0u; i < static_cast<uint32_t>(importedData.items.size()); ++i)
        {
            if (shouldPrepare)
            {
                auto exporter = m_exporterRegistry.create(importedData.items[i].getType());

                if (exporter == nullptr)
                {
                    importedData.result.allSuccess = false;
                    importedData.result.firstNonSuccessResult =  Result::Error(ErrorType::NoExporterForImportedDataType);
                    importedData.result.errorIndex = i;

                    return Result::Error(ErrorType::ProcessFailedSeeIndividualItemResult);
                }

                auto result = exporter->prepare(importedData, settings, i);

                if (!result.success)
                {
                    importedData.result.allSuccess = false;
                    importedData.result.firstNonSuccessResult = result;
                    importedData.result.errorIndex = i;

                    return Result::Error(ErrorType::ProcessFailedSeeIndividualItemResult);
                }
            }
        }

        return Result::Success();
    }

    Result ImportService::importForWriting(ImportSourceType sourceType, std::string_view location, std::span<std::byte const> sourceBytes, ImportSettings const& settings, std::span<ImportCompanion const> companions, WriteableImportResults& writeableResults) noexcept
    {
        // Import from one external file
        Result const importResult = importForMemory(sourceType, location, sourceBytes, settings, companions, writeableResults.importedData, false);

        if (!importResult.success || writeableResults.importedData.items.empty())
        {
            return importResult;
        }

        const uint32_t itemCount = static_cast<uint32_t>(writeableResults.importedData.items.size());
        writeableResults.bytes.resize(itemCount);

        for (uint32_t i = 0u; i < itemCount; ++i)
        {
            auto& importedDataItem = writeableResults.importedData.items[i];
            auto exporter = m_exporterRegistry.create(importedDataItem.getType());

            if (exporter == nullptr)
            {
                writeableResults.importedData.result.allSuccess = false;
                writeableResults.importedData.result.firstNonSuccessResult = Result::Error(ErrorType::NoExporterForImportedDataType);
                writeableResults.importedData.result.errorIndex = i;

                return Result::Error(ErrorType::ProcessFailedSeeIndividualItemResult);
            }

            const Result prepareResult = exporter->prepare(writeableResults.importedData, settings, i);

            if (!prepareResult.success)
            {
                return prepareResult;
            }

            const Result exportResult = exporter->write(writeableResults.bytes[i], writeableResults.importedData, i);

            if (!exportResult.success)
            {
                return exportResult;
            }
        }

        return Result::Success();
    }

    namespace
    {
        /// <summary>
        /// Ensures all names are safe for use as file names and asset keys.
        /// Any unsafe names are either modified to remove the offending characters or set to empty.
        /// </summary>
        void sanitizeItemNames(ImportedData& importedData) noexcept
        {
            if (importedData.items.empty())
            {
                return;
            }

            for (auto& importedDataItem : importedData.items)
            {
                const auto lowercaseName = toLowercase(importedDataItem.getName());
                auto sanitizedName = File::SanitizeFilename(lowercaseName);

                if (File::IsReservedFileName(sanitizedName))
                {
                    // Entire name is invalid. Clear it, and let the follow-up call to ensureItemsHaveNames give it a name.
                    importedDataItem.setName("");
                }
                else
                {
                    importedDataItem.setName(sanitizedName);
                }
            }
        }

        /// <summary>
        /// Assigns a name based on the item type if it does not already have a name.
        /// For example: mesh_0, mesh_1, material_0, etc.
        /// </summary>
        void ensureItemsHaveNames(ImportedData& importedData) noexcept
        {
            if (importedData.items.empty())
            {
                return;
            }

            std::unordered_map<uint32_t, uint32_t> unnamedItemsOfTypeCount;

            for (auto& importedDataItem : importedData.items)
            {
                if (!importedDataItem.getName().empty())
                {
                    continue;
                }

                const uint32_t key = static_cast<uint32_t>(importedDataItem.getType());
                const uint32_t count = unnamedItemsOfTypeCount[key];        // defaults to 0

                importedDataItem.setName(std::format("{}_{}", ImportedDataTypeNames[key], count));
                unnamedItemsOfTypeCount[key] = count + 1;
            }
        }

        /// <summary>
        /// Ensures all item names are unique.
        /// If there are any duplicated names then they are appened with the current duplication count.
        /// For example: wall (first), wall_1, wall_2, wall_3, etc.
        /// Names are also all set to lowercase as part of the deduplication process.
        /// </summary>
        void deduplicateItemNames(ImportedData& importedData) noexcept
        {
            if (importedData.items.empty())
            {
                return;
            }

            std::unordered_set<uint64_t> isNameTaken;
            isNameTaken.reserve(importedData.items.size());

            for (auto& importedDataItem : importedData.items)
            {
                const auto originalName = importedDataItem.getName();
                auto uniqueName = std::string(originalName);
                auto uniqueNameId = StringId(uniqueName);
                auto occurrenceCount = 0u;

                while (isNameTaken.contains(uniqueNameId.value))
                {
                    occurrenceCount++;
                    uniqueName = std::format("{}_{}", originalName, occurrenceCount);
                    uniqueNameId = StringId(uniqueName);
                }

                isNameTaken.insert(uniqueNameId.value);
                importedDataItem.setName(uniqueName);
            }
        }
    }

    void sanitizeAndDeduplicateImportedItemNames(ImportedData& importedData) noexcept
    {
        sanitizeItemNames(importedData);
        ensureItemsHaveNames(importedData);
        deduplicateItemNames(importedData);

        importedData.propagateNameUpdates();
    }
}
