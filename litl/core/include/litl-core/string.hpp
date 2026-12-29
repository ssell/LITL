#ifndef LITL_CORE_STRING_H__
#define LITL_CORE_STRING_H__

#include <cctype>
#include <string>
#include <string_view>

#include "litl-core/api.hpp"

namespace litl
{
    /// <summary>
    /// Converts the provided string to lowercase.
    /// </summary>
    [[nodiscard]] LITL_API std::string toLowercase(std::string_view str) noexcept;

    /// <summary>
    /// Returns a view of the string with the leading whitespace ommitted.
    /// </summary>
    [[nodiscard]] LITL_API std::string_view trimLeadingWhitespace(std::string_view str) noexcept;

    /// <summary>
    /// Returns true if the specified character is whitespace.
    /// </summary>
    [[nodiscard]] LITL_API bool isWhitespace(char c) noexcept;

    /// <summary>
    /// Returns the index of the first whitespace character in the string view.
    /// Returns std::string_view::npos if there are no whitespace characters.
    /// </summary>
    [[nodiscard]] LITL_API size_t findFirstWhitespace(std::string_view str) noexcept;

    /// <summary>
    /// Returns the index of the first non-whitespace character in the string view.
    /// Returns std::string_view::npos if there are no non-whitespace characters.
    /// </summary>
    [[nodiscard]] LITL_API size_t findFirstNonWhitespace(std::string_view str) noexcept;

    /// <summary>
    /// Compares the two strings and returns true if they are equal.
    /// </summary>
    [[nodiscard]] LITL_API bool stringsEquals(std::string_view a, std::string_view b, bool ignoreCase) noexcept;

    /// <summary>
    /// Compares the two strings and returns true if they are equal.
    /// This particular implementation expects that the first string is already lowercase.
    /// </summary>
    [[nodiscard]] LITL_API bool stringsEqualFirstLowercase(std::string_view lowercase, std::string_view unknowncase) noexcept;
}

#endif