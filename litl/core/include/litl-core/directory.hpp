#ifndef LITL_CORE_DIRECTORY_H__
#define LITL_CORE_DIRECTORY_H__

#include <cstdint>
#include <string>
#include <string_view>

#include "litl-core/api.hpp"

namespace litl
{
    class Directory
    {
    public:

        [[nodiscard]] LITL_API static bool exists(std::string_view path) noexcept;
        [[nodiscard]] LITL_API static bool ensureExists(std::string_view path) noexcept;
        [[nodiscard]] LITL_API static bool deleteRecursive(std::string_view path) noexcept;
        [[nodiscard]] LITL_API static std::string absolutePath(std::string_view directory) noexcept;
        [[nodiscard]] LITL_API static std::string appendFolder(std::string_view directory, std::string_view folder) noexcept;
        [[nodiscard]] LITL_API static uint32_t fileCount(std::string_view directory, bool recursive) noexcept;
    };
}

#endif