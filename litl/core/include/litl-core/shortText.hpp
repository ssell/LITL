#ifndef LITL_CORE_SHORT_TEXT_H__
#define LITL_CORE_SHORT_TEXT_H__

#include <array>
#include <cstddef>
#include <string_view>

namespace litl
{
    /// <summary>
    /// UTF-8 text with a fixed maximum length, which is stored in place. Unlike a std::string it can be copied like any other plain value, and so be part of a component.
    /// </summary>
    class ShortText final
    {
    public:

        /// <summary>
        /// The maximum length in bytes. Characters outside of ASCII use 2 to 4 bytes.
        /// </summary>
        static constexpr size_t MaxLength = 63u;

        constexpr ShortText() noexcept = default;

        /// <summary>
        /// Text that is too long is cut off, but never in the middle of a character. See fits.
        /// </summary>
        constexpr ShortText(std::string_view text) noexcept
        {
            text = text.substr(0u, text.find('\0'));
            size_t length = text.size();

            if (length > MaxLength)
            {
                length = MaxLength;

                // The first byte that is left out must not be a continuation of the character before it.
                while ((length > 0u) && ((static_cast<unsigned char>(text[length]) & 0xC0u) == 0x80u))
                {
                    --length;
                }
            }

            for (size_t i = 0u; i < length; ++i)
            {
                m_text[i] = text[i];
            }
        }

        constexpr ShortText(char const* text) noexcept
            : ShortText(std::string_view{ text })
        {

        }

        /// <summary>
        /// Can the text be stored without losing any of it?
        /// </summary>
        [[nodiscard]] static constexpr bool fits(std::string_view text) noexcept
        {
            return (text.size() <= MaxLength) && !text.contains('\0');
        }

        /// <summary>
        /// The view is null-terminated, and valid for as long as this object is.
        /// </summary>
        [[nodiscard]] constexpr std::string_view view() const noexcept
        {
            return std::string_view{ m_text.data() };
        }

        [[nodiscard]] constexpr bool empty() const noexcept
        {
            return (m_text[0] == '\0');
        }

        [[nodiscard]] constexpr bool operator==(ShortText const& other) const noexcept = default;

    private:

        std::array<char, MaxLength + 1u> m_text{};      // All that follows the text is 0
    };
}

#endif
