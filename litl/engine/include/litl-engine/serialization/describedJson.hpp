#ifndef LITL_ENGINE_SERIALIZATION_DESCRIBED_JSON_H__
#define LITL_ENGINE_SERIALIZATION_DESCRIBED_JSON_H__

#include <string>
#include <string_view>
#include <vector>

#include "litl-core/api.hpp"
#include "litl-core/reflection/field.hpp"

namespace litl
{
    /// <summary>
    /// Writes the described fields of an object to JSON. Fields with the notSaved hint are left out.
    /// 
    /// Enums are written by name, and vectors, colors, and quaternions as arrays. The order of a quaternion is x, y, z, w.
    /// </summary>
    /// <param name="type">Describes the object.</param>
    /// <param name="object">Must be of the described type.</param>
    /// <param name="problems">A message is added for each field that can not be written, such as one that is not a number. These are left out.</param>
    [[nodiscard]] LITL_API std::string writeDescribedJson(StructType const& type, void const* object, std::vector<std::string>& problems) noexcept;

    /// <summary>
    /// Sets the described fields of an object to the values in the JSON.
    /// 
    /// A field that is missing or has an invalid value is left as it is, and does not affect the others. The ranges in the hints are not enforced.
    /// </summary>
    /// <param name="type">Describes the object.</param>
    /// <param name="object">Must be of the described type.</param>
    /// <param name="json"></param>
    /// <param name="problems">A message is added for each field that is missing, unknown, or invalid.</param>
    /// <returns>False, and the object is not changed, if the text is not a valid JSON object.</returns>
    [[nodiscard]] LITL_API bool readDescribedJson(StructType const& type, void* object, std::string_view json, std::vector<std::string>& problems) noexcept;

    template<Described T>
    [[nodiscard]] std::string writeDescribedJson(T const& object, std::vector<std::string>& problems) noexcept
    {
        return writeDescribedJson(StructTypeOf<T>, &object, problems);
    }

    template<Described T>
    [[nodiscard]] bool readDescribedJson(T& object, std::string_view json, std::vector<std::string>& problems) noexcept
    {
        return readDescribedJson(StructTypeOf<T>, &object, json, problems);
    }
}

#endif
