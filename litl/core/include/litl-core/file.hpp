#ifndef LITL_CORE_FILE_H__
#define LITL_CORE_FILE_H__

#include <cstdint>
#include <ctime>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "litl-core/api.hpp"

namespace litl
{
    class File
    {
    public:

        LITL_API File();
        LITL_API File(std::string_view path);
        LITL_API File(std::filesystem::path const& path);
        LITL_API File(std::filesystem::directory_entry const& entry);

        [[nodiscard]] LITL_API bool operator==(File const& other) const noexcept;

        /// <summary>
        /// Erases the file. Returns true if successfully erased, otherwise will return false.
        /// </summary>
        /// <returns></returns>
        LITL_API bool erase() noexcept;

        /// <summary>
        /// Erases the file at the specified path if it exists. Returns true if successfully erased, otherwise will return false.
        /// </summary>
        /// <param name="path"></param>
        /// <returns></returns>
        LITL_API static bool erase(std::string_view path) noexcept;

        /// <summary>
        /// Refereshes tracked information about the file such as size and last write time.
        /// </summary>
        /// <returns>Can return false if the refresh failed. For instance, if the file no longer exists.</returns>
        LITL_API bool refresh() noexcept;

        /// <summary>
        /// Returns the path to the file local from the current directory that the application is running from.
        /// </summary>
        [[nodiscard]] LITL_API std::string localPath() const noexcept;

        /// <summary>
        /// Returns the absolute path to the file.
        /// </summary>
        [[nodiscard]] LITL_API std::string absolutePath() const noexcept;

        /// <summary>
        /// Returns the path of the parent folder for this file.
        /// </summary>
        [[nodiscard]] LITL_API std::string parentFolderPath() const noexcept;

        /// <summary>
        /// Returns the name of the file, without the extension.
        /// </summary>
        [[nodiscard]] LITL_API std::string name() const noexcept;

        /// <summary>
        /// Returns the file extension. This includes the "."
        /// For example "image.png" would return ".png" and "file.tar.gz" would return ".gz"
        /// </summary>
        [[nodiscard]] LITL_API std::string extension() const noexcept;

        /// <summary>
        /// Size of the file in bytes.
        /// This value can be refreshed if out-of-date using refresh().
        /// </summary>
        [[nodiscard]] LITL_API uint32_t size() const noexcept;

        /// <summary>
        /// Last time the file was written to.
        /// This value can be refreshed if out-of-date using refresh().
        /// </summary>
        [[nodiscard]] LITL_API std::time_t lastWriteTime() const noexcept;

        /// <summary>
        /// Refreshes the write time of the file and returns true if it has been written to since the last write time.
        /// </summary>
        [[nodiscard]] LITL_API bool wasUpdated() noexcept;

        /// <summary>
        /// Returns the path relative to a parent directory.
        /// For example a file "C:\\Projects\\LITL\\assets\\mesh\\triangle.fbx" relative to "assets" would return "mesh\\triangle.fbx".
        /// </summary>
        [[nodiscard]] LITL_API std::string relativeTo(std::string_view parentDir) const noexcept;

        /// <summary>
        /// Returns if the file exists or not.
        /// If there was an error checking the file then std::nullopt will be returned instead.
        /// </summary>
        [[nodiscard]] LITL_API bool exists() const noexcept;

        [[nodiscard]] LITL_API static bool exists(std::string_view path) noexcept;

        /// <summary>
        /// Reads the contents of the file synchronously.
        /// If there was an error reading the file then std::nullopt will be returned instead.
        /// </summary>
        [[nodiscard]] LITL_API std::optional<std::vector<std::byte>> readAllBytes() const noexcept;

        /// <summary>
        /// Reads the contents of the file synchronously into the provided vector.
        /// Returns false if there was an error reading the file.
        /// </summary>
        [[nodiscard]] LITL_API bool readAllBytes(std::vector<std::byte>& bytes) const noexcept;

        /// <summary>
        /// 
        /// </summary>
        LITL_API bool writeAllBytes(std::span<std::byte const> bytes) const noexcept;

        /// <summary>
        /// Returns true if the provided filename is on the internal reserved list. This is the name excluding extension or path.
        /// This check is case insensitive. For example both "con" and "CON" would return true.
        /// </summary>
        [[nodiscard]] LITL_API static bool IsReservedFileName(std::string_view name) noexcept;

        /// <summary>
        /// Strips/replaces all characters unsafe for a file name. This includes: slashes, colon, whitespace runs, trailing dots and spaces, and operating system specific sets such as *?"<>|
        /// </summary>
        [[nodiscard]] LITL_API static std::string SanitizeFilename(std::string_view name) noexcept;

        [[nodiscard]] LITL_API std::filesystem::path const& getFileSystemPath() const noexcept;

        [[nodiscard]] LITL_API static std::optional<std::filesystem::path> ResolvePath(std::filesystem::path const& base, std::string_view referencePath) noexcept;

    private:

        std::filesystem::path m_file;
        std::filesystem::file_time_type m_lastWriteTime{};
        uint32_t m_fileBytes{ 0u };
    };
}

#endif