#ifndef LITL_ENGINE_SERIALIZATION_JSON_VALUE_H__
#define LITL_ENGINE_SERIALIZATION_JSON_VALUE_H__

#include <string>
#include <string_view>
#include <vector>

#include <glaze/json.hpp>

#include "litl-core/reflection/field.hpp"

namespace litl
{
    // Only for use inside of the engine, so that games do not depend on glaze. See describedJson.hpp for the public functions.

    /// <summary>
    /// Any JSON value. The members of an object keep the order that they were added in.
    /// </summary>
    using JsonValue = glz::generic_i64;

    [[nodiscard]] std::string jsonToText(JsonValue const& value) noexcept;

    /// <summary>
    /// Returns false, and sets the error, if the text is not valid JSON.
    /// </summary>
    [[nodiscard]] bool jsonFromText(std::string_view text, JsonValue& value, std::string& error) noexcept;

    /// <summary>
    /// Same as writeDescribedJson, but for a part of a document.
    /// </summary>
    /// <param name="path">Where the object is in the document, for the messages. Empty if it is the whole document.</param>
    [[nodiscard]] JsonValue describedToJson(StructType const& type, void const* object, std::string_view path, std::vector<std::string>& problems) noexcept;

    /// <summary>
    /// Same as readDescribedJson, but for a part of a document. Returns true if any field was set.
    /// </summary>
    /// <param name="path">Where the object is in the document, for the messages. Empty if it is the whole document.</param>
    bool describedFromJson(StructType const& type, void* object, JsonValue const& json, std::string_view path, std::vector<std::string>& problems) noexcept;
}

#endif
