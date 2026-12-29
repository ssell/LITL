#ifndef LITL_IMPORT_IMPORTER_H__
#define LITL_IMPORT_IMPORTER_H__

#include <array>
#include <concepts>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "litl-import/result.hpp"
#include "litl-import/importedData.hpp"
#include "litl-import/importSourceType.hpp"
#include "litl-import/importSettings.hpp"
#include "litl-import/importDependencies.hpp"

namespace litl::import
{
    /// <summary>
    /// A file, such as an image, that is embedded within the file being imported. The name and bytes must outlive the import.
    /// </summary>
    struct EmbeddedImportRequest final
    {
        ImportSourceType sourceType{ ImportSourceType::Unknown };
        std::string_view name;
        std::span<std::byte const> sourceBytes;
        ImportSettings settings;
    };

    class EmbeddedImporter
    {
    public:

        /// <summary>
        /// Imports all of the requests, in parallel, and appends the results to the ImportedData in the same order as the requests.
        /// Returns the ImportedData::items index for each request, or std::nullopt for each one that failed.
        /// 
        /// Blocks until all are complete. As this appends to ImportedData::items, any pointers into it are invalidated unless there is reserved space.
        /// </summary>
        [[nodiscard]] virtual std::vector<std::optional<uint32_t>> importEmbedded(std::span<EmbeddedImportRequest const> requests) const noexcept = 0;
    };

    struct ImportContext final
    {
        std::string_view location;
        ImportSettings settings;
        std::span<ImportCompanion const> companions;
        EmbeddedImporter const& embeddedImporter;
    };


    class Importer
    {
    public:

        virtual ~Importer() = default;

        [[nodiscard]] virtual Result import(ImportContext const& context, std::span<std::byte const> sourceBytes, ImportedData& importedData) noexcept = 0;
        [[nodiscard]] virtual Result scanDependencies(std::string_view location, std::span<std::byte const> sourceBytes, ImportSettings const& settings, std::vector<ImportDependency>& outDependencies) noexcept;
    };

    template <typename T>
    concept ValidImporter = std::derived_from<T, Importer>&& std::default_initializable<T> && requires 
    {
        { T::ImporterName }     -> std::convertible_to<std::string_view>;
        { T::SupportedTypes }   -> std::convertible_to<std::span<const ImportSourceType>>;
    };
}

#endif