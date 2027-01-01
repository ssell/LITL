#ifndef LITL_CORE_STRING_ID_NAMES_H__
#define LITL_CORE_STRING_ID_NAMES_H__

#include <string_view>

#include "litl-core/api.hpp"
#include "litl-core/stringId.hpp"

namespace litl
{
    /// <summary>
    /// Returns the id of the name, and remembers the name so that it can later be found with getStringIdName.
    ///
    /// For ids that are kept in place of their text, but that have to be shown or written to a file again. The name does not have to belong to
    /// anything that exists. Names are never forgotten, so do not use this for text that is different each time. Can be called from any thread.
    /// </summary>
    LITL_API StringId rememberStringId(std::string_view name) noexcept;

    /// <summary>
    /// Returns the name that was remembered for the id, or nothing if there is none. It stays valid until the program ends. Can be called from any thread.
    /// </summary>
    [[nodiscard]] LITL_API std::string_view getStringIdName(StringId id) noexcept;
}

#endif
