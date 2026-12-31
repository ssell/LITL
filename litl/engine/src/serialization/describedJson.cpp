#include <array>
#include <charconv>
#include <cmath>
#include <format>
#include <limits>
#include <optional>

#include "litl-core/math/types.hpp"
#include "litl-core/shortText.hpp"
#include "litl-engine/serialization/describedJson.hpp"
#include "jsonValue.hpp"

namespace litl
{
    namespace
    {
        struct JsonWriteOptions : glz::opts
        {
            bool new_lines_in_arrays = false;       // Vectors are easier to read on a single line.
        };

        struct JsonReadOptions : glz::opts
        {
            bool validate_trailing_whitespace = true;
        };

        [[nodiscard]] std::string joinPath(std::string_view path, std::string_view name)
        {
            return path.empty() ? std::string{ name } : std::format("{}.{}", path, name);
        }

        // ---------------------------------------------------------------------------------
        // Writing
        // ---------------------------------------------------------------------------------

        /// <summary>
        /// Returns the double with the shortest text that is still read as the same float. A cast would write 0.95f as 0.949999988079071.
        /// </summary>
        [[nodiscard]] double toShortestDouble(float value) noexcept
        {
            std::array<char, 32> text{};
            const auto written = std::to_chars(text.data(), text.data() + text.size(), value);

            double result = value;
            std::from_chars(text.data(), written.ptr, result);
            return result;
        }

        template<size_t N>
        [[nodiscard]] std::optional<JsonValue> writeFloats(std::array<float, N> const& values)
        {
            JsonValue::array_t array(N);

            for (size_t i = 0u; i < N; ++i)
            {
                // JSON has neither infinity nor NaN, and glaze writes a null for them.
                if (!std::isfinite(values[i]))
                {
                    return std::nullopt;
                }

                array[i] = toShortestDouble(values[i]);
            }

            JsonValue result{};

            if constexpr (N == 1u)
            {
                result = array[0];
            }
            else
            {
                result = array;
            }

            return result;
        }

        /// <summary>
        /// Can the text be read again after it was written? Not if it is invalid UTF-8, in which case the whole file could no longer be read.
        /// </summary>
        [[nodiscard]] bool isValidText(std::string_view text) noexcept
        {
            JsonValue value{};
            value = text;

            std::string error{};
            return jsonFromText(jsonToText(value), value, error);
        }

        /// <summary>
        /// Writes a value that is not a struct. Returns nothing, and adds a problem, if that is not possible.
        /// </summary>
        [[nodiscard]] std::optional<JsonValue> writeValue(FieldType const& type, void const* value, std::string const& path, std::vector<std::string>& problems)
        {
            std::optional<JsonValue> result{};

            switch (type.kind)
            {
            case FieldKind::Bool:
                result.emplace() = *static_cast<bool const*>(value);
                return result;

            case FieldKind::Int32:
                result.emplace() = *static_cast<int32_t const*>(value);
                return result;

            case FieldKind::UInt32:
                result.emplace() = *static_cast<uint32_t const*>(value);
                return result;

            case FieldKind::Enum:
            {
                const auto name = type.enumType->toName(value);

                if (name.empty())
                {
                    problems.push_back(std::format("'{}' was not written, as its value has no name.", path));
                    return std::nullopt;
                }

                result.emplace() = name;
                return result;
            }

            case FieldKind::Float:
                result = writeFloats(std::array{ *static_cast<float const*>(value) });
                break;

            case FieldKind::Vec2:
            {
                auto const& v = *static_cast<vec2 const*>(value);
                result = writeFloats(std::array{ v.x(), v.y() });
                break;
            }

            case FieldKind::Vec3:
            {
                auto const& v = *static_cast<vec3 const*>(value);
                result = writeFloats(std::array{ v.x(), v.y(), v.z() });
                break;
            }

            case FieldKind::Vec4:
            {
                auto const& v = *static_cast<vec4 const*>(value);
                result = writeFloats(std::array{ v.x(), v.y(), v.z(), v.w() });
                break;
            }

            case FieldKind::Quat:
            {
                auto const& q = *static_cast<quat const*>(value);
                result = writeFloats(std::array{ q.x(), q.y(), q.z(), q.w() });
                break;
            }

            case FieldKind::Color:
            {
                auto const& c = *static_cast<color const*>(value);
                result = writeFloats(std::array{ c.r(), c.g(), c.b(), c.a() });
                break;
            }

            case FieldKind::Text:
            {
                const auto text = static_cast<ShortText const*>(value)->view();

                if (!isValidText(text))
                {
                    problems.push_back(std::format("'{}' was not written, as it is not valid UTF-8.", path));
                    return std::nullopt;
                }

                result.emplace() = text;
                return result;
            }

            case FieldKind::Struct:
                break;      // See describedToJson
            }

            if (!result.has_value())
            {
                problems.push_back(std::format("'{}' was not written, as it is infinite or not a number.", path));
            }

            return result;
        }

        // ---------------------------------------------------------------------------------
        // Reading
        // ---------------------------------------------------------------------------------

        [[nodiscard]] std::optional<double> readNumber(JsonValue const& json) noexcept
        {
            if (auto const* integer = json.get_if<int64_t>())
            {
                return static_cast<double>(*integer);
            }

            if (auto const* number = json.get_if<double>())
            {
                return *number;
            }

            return std::nullopt;
        }

        /// <summary>
        /// Integers may also be written like 5.0, but must not have a fraction and must fit in T.
        /// </summary>
        template<typename T>
        [[nodiscard]] bool readInteger(JsonValue const& json, T& value) noexcept
        {
            const auto number = readNumber(json);

            if (!number.has_value() || (std::trunc(*number) != *number) || (*number < std::numeric_limits<T>::lowest()) || (*number > std::numeric_limits<T>::max()))
            {
                return false;
            }

            value = static_cast<T>(*number);
            return true;
        }

        template<size_t N>
        [[nodiscard]] bool readFloats(JsonValue const& json, std::array<float, N>& values) noexcept
        {
            auto const* array = json.get_if<JsonValue::array_t>();

            if ((N > 1u) && ((array == nullptr) || (array->size() != N)))
            {
                return false;
            }

            for (size_t i = 0u; i < N; ++i)
            {
                const auto number = readNumber((N > 1u) ? (*array)[i] : json);

                if (!number.has_value() || (std::abs(*number) > std::numeric_limits<float>::max()))
                {
                    return false;
                }

                values[i] = static_cast<float>(*number);
            }

            return true;
        }

        /// <summary>
        /// Reads x, y, z, w. The result is normalized, as rotations do not work with other quaternions and files can be edited by hand.
        /// </summary>
        [[nodiscard]] bool readQuat(JsonValue const& json, quat& value) noexcept
        {
            constexpr double MinLength = 1e-6;
            constexpr double Tolerance = 1e-5;

            std::array<float, 4> v{};

            if (!readFloats(json, v))
            {
                return false;
            }

            const double length = std::sqrt((double{ v[0] } * v[0]) + (double{ v[1] } * v[1]) + (double{ v[2] } * v[2]) + (double{ v[3] } * v[3]));

            if (length < MinLength)
            {
                return false;
            }

            // Those that are already normalized are not changed, so that nothing is lost by saving and loading.
            if (std::abs(length - 1.0) > Tolerance)
            {
                for (float& component : v)
                {
                    component = static_cast<float>(component / length);
                }
            }

            value = quat{ v[3], v[0], v[1], v[2] };
            return true;
        }

        /// <summary>
        /// Reads a value that is not a struct. Returns false, and does not change the value, if the JSON is not valid for the type.
        /// </summary>
        [[nodiscard]] bool readValue(FieldType const& type, JsonValue const& json, void* value) noexcept
        {
            switch (type.kind)
            {
            case FieldKind::Bool:
                if (auto const* boolean = json.get_if<bool>())
                {
                    *static_cast<bool*>(value) = *boolean;
                    return true;
                }
                return false;

            case FieldKind::Int32:
                return readInteger(json, *static_cast<int32_t*>(value));

            case FieldKind::UInt32:
                return readInteger(json, *static_cast<uint32_t*>(value));

            case FieldKind::Float:
                if (std::array<float, 1> v{}; readFloats(json, v))
                {
                    *static_cast<float*>(value) = v[0];
                    return true;
                }
                return false;

            case FieldKind::Vec2:
                if (std::array<float, 2> v{}; readFloats(json, v))
                {
                    *static_cast<vec2*>(value) = vec2{ v[0], v[1] };
                    return true;
                }
                return false;

            case FieldKind::Vec3:
                if (std::array<float, 3> v{}; readFloats(json, v))
                {
                    *static_cast<vec3*>(value) = vec3{ v[0], v[1], v[2] };
                    return true;
                }
                return false;

            case FieldKind::Vec4:
                if (std::array<float, 4> v{}; readFloats(json, v))
                {
                    *static_cast<vec4*>(value) = vec4{ v[0], v[1], v[2], v[3] };
                    return true;
                }
                return false;

            case FieldKind::Quat:
                return readQuat(json, *static_cast<quat*>(value));

            case FieldKind::Color:
                if (std::array<float, 4> v{}; readFloats(json, v))
                {
                    *static_cast<color*>(value) = color{ v[0], v[1], v[2], v[3] };
                    return true;
                }
                return false;

            case FieldKind::Enum:
            {
                auto const* name = json.get_if<std::string>();
                return (name != nullptr) && type.enumType->fromName(*name, value);
            }

            case FieldKind::Text:
            {
                auto const* text = json.get_if<std::string>();

                if ((text == nullptr) || !ShortText::fits(*text))
                {
                    return false;
                }

                *static_cast<ShortText*>(value) = ShortText{ std::string_view{ *text } };
                return true;
            }

            case FieldKind::Struct:
                return false;       // See describedFromJson
            }

            return false;
        }

        /// <summary>
        /// Describes what a field accepts, for the messages.
        /// </summary>
        [[nodiscard]] std::string getExpected(FieldType const& type)
        {
            switch (type.kind)
            {
            case FieldKind::Bool:   return "true or false";
            case FieldKind::Int32:  return "a whole number";
            case FieldKind::UInt32: return "a whole number that is not negative";
            case FieldKind::Float:  return "a number";
            case FieldKind::Vec2:   return "2 numbers";
            case FieldKind::Vec3:   return "3 numbers";
            case FieldKind::Vec4:   return "4 numbers";
            case FieldKind::Quat:   return "4 numbers (x, y, z, w) that are not all 0";
            case FieldKind::Color:  return "4 numbers (red, green, blue, alpha)";
            case FieldKind::Text:   return std::format("text of at most {} bytes", ShortText::MaxLength);
            case FieldKind::Struct: return "an object";
            case FieldKind::Enum:
            {
                std::string names = "one of ";

                for (size_t i = 0u; i < type.enumType->valueCount; ++i)
                {
                    names += std::format("{}\"{}\"", (i == 0u) ? "" : ", ", type.enumType->nameAt(i));
                }

                return names;
            }
            }

            return "another type";
        }
    }

    // -------------------------------------------------------------------------------------
    // JsonValue
    // -------------------------------------------------------------------------------------

    std::string jsonToText(JsonValue const& value) noexcept
    {
        std::string text{};
        [[maybe_unused]] const auto error = glz::write<JsonWriteOptions{ { .prettify = true } }>(value, text);     // Can only fail for types that are not in a JsonValue
        return text;
    }

    bool jsonFromText(std::string_view text, JsonValue& value, std::string& error) noexcept
    {
        const std::string buffer{ text };       // glaze needs it to be null-terminated
        JsonValue result{};

        if (const auto readError = glz::read<JsonReadOptions{}>(result, buffer))
        {
            error = glz::format_error(readError, buffer);
            return false;
        }

        value = std::move(result);
        return true;
    }

    JsonValue describedToJson(StructType const& type, void const* object, std::string_view path, std::vector<std::string>& problems) noexcept
    {
        JsonValue json{};
        json = JsonValue::object_t{};

        for (auto const& field : type.fields)
        {
            if (field.hints.notSaved)
            {
                continue;
            }

            const auto fieldPath = joinPath(path, field.name);

            field.inspect(object, [&](void const* value)
                {
                    if (field.type.kind == FieldKind::Struct)
                    {
                        json[field.name] = describedToJson(*field.type.structType, value, fieldPath, problems);
                    }
                    else if (const auto written = writeValue(field.type, value, fieldPath, problems); written.has_value())
                    {
                        json[field.name] = *written;
                    }
                });
        }

        return json;
    }

    bool describedFromJson(StructType const& type, void* object, JsonValue const& json, std::string_view path, std::vector<std::string>& problems) noexcept
    {
        auto const* members = json.get_if<JsonValue::object_t>();

        if (members == nullptr)
        {
            problems.push_back(std::format("'{}' is invalid and was skipped. It must be an object.", path));
            return false;
        }

        for (auto const& [name, value] : *members)
        {
            Field const* field = type.findField(name);

            if (field == nullptr)
            {
                problems.push_back(std::format("'{}' is unknown and was skipped.", joinPath(path, name)));
            }
            else if (field->hints.notSaved)
            {
                problems.push_back(std::format("'{}' is not a saved value and was skipped.", joinPath(path, name)));
            }
        }

        bool anySet = false;

        // In the order of the description and not that of the file, so that it is always the same for setters that depend on each other.
        for (auto const& field : type.fields)
        {
            if (field.hints.notSaved)
            {
                continue;
            }

            const auto fieldPath = joinPath(path, field.name);
            const auto member = members->find(field.name);

            if (member == members->end())
            {
                problems.push_back(std::format("'{}' is missing.", fieldPath));
                continue;
            }

            JsonValue const& value = member->second;

            field.edit(object, [&](void* copy)
                {
                    bool changed = false;

                    if (field.type.kind == FieldKind::Struct)
                    {
                        changed = describedFromJson(*field.type.structType, copy, value, fieldPath, problems);
                    }
                    else
                    {
                        changed = readValue(field.type, value, copy);

                        if (!changed)
                        {
                            problems.push_back(std::format("'{}' is invalid and was skipped. It must be {}.", fieldPath, getExpected(field.type)));
                        }
                    }

                    anySet = anySet || changed;
                    return changed;
                });
        }

        return anySet;
    }

    // -------------------------------------------------------------------------------------
    // Public
    // -------------------------------------------------------------------------------------

    std::string writeDescribedJson(StructType const& type, void const* object, std::vector<std::string>& problems) noexcept
    {
        return jsonToText(describedToJson(type, object, "", problems));
    }

    bool readDescribedJson(StructType const& type, void* object, std::string_view json, std::vector<std::string>& problems) noexcept
    {
        JsonValue value{};
        std::string error{};

        if (!jsonFromText(json, value, error))
        {
            problems.push_back(std::format("Not valid JSON: {}", error));
            return false;
        }

        if (!value.holds<JsonValue::object_t>())
        {
            problems.push_back("The JSON must be an object.");
            return false;
        }

        describedFromJson(type, object, value, "", problems);
        return true;
    }
}
